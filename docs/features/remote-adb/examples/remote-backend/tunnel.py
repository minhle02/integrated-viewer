# /// script
# requires-python = ">=3.12"
# dependencies = [
#   "aiortc>=1.15.0",
#   "flatbuffers>=25.12.19",
#   "httpx>=0.28.1",
#   "websockets>=16.0",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-macosx_11_0_arm64.whl ; platform_machine == 'arm64' and sys_platform == 'darwin'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-manylinux_2_28_aarch64.whl ; platform_machine == 'aarch64' and sys_platform == 'linux'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-manylinux_2_28_x86_64.whl ; platform_machine == 'x86_64' and sys_platform == 'linux'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-win_amd64.whl ; sys_platform == 'win32'",
# ]
# ///
"""The ADB server of a remote backend, offered to the app on stdin and stdout.

The tunnel is that of the v3 remote client: one PacketMux session, over WebSocket, WebRTC, or
WebRTC with a WebSocket fallback. Where the client listens on a local port, this speaks the wire of
docs/features/remote-adb/DESIGN.md, so nothing listens:

    [u32 length, little-endian] [a Message of modules/platform/schema/tunnel.fbs]

tunnel_generated.py beside this file is that schema, as flatc writes it.

The script ends when its input ends. The error output goes to the plugin log.
"""

import argparse
import asyncio
import contextlib
import logging
import ssl
import struct
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass

import flatbuffers
import httpx
from packetmux import (
    Client,
    ClientOptions,
    ClientState,
    NoConnection,
    PacketMuxError,
    Reason,
    Transport,
    TransportClosed,
    connect,
    stream_type,
)
from websockets.asyncio.client import connect as open_websocket
from websockets.exceptions import ConnectionClosed

sys.dont_write_bytecode = True  # the folder of a plugin is not for caches
import tunnel_generated as fb  # noqa: E402

log = logging.getLogger("tunnel")

# --- The wire ------------------------------------------------------------------------------------

LENGTH = struct.Struct("<I")

# app -> helper
HELLO, OPEN, WRITE = fb.Body.Hello, fb.Body.Open, fb.Body.Write
RECEIVE, CLOSE = fb.Body.Receive, fb.Body.Close
# helper -> app
OPENED, WRITTEN, DATA = fb.Body.Opened, fb.Body.Written, fb.Body.Data
FAILED, STATUS = fb.Body.Failed, fb.Body.Status


def _bytes_of(table) -> bytes:
    """The bytes of the first field, a [ubyte], without a copy of each one."""
    offset = table._tab.Offset(4)
    if not offset:
        return b""
    start = table._tab.Vector(offset)
    return bytes(table._tab.Bytes[start : start + table._tab.VectorLen(offset)])


def read_frame() -> tuple[int, int, object] | None:
    """The next message of the app, or None at the end of the input.

    Its kind, its channel, and its value: the bytes of WRITE, the number of RECEIVE, else None.
    """
    head = sys.stdin.buffer.read(LENGTH.size)
    if len(head) < LENGTH.size:
        return None
    (length,) = LENGTH.unpack(head)
    body = sys.stdin.buffer.read(length)
    if len(body) < length:
        return None
    message = fb.Message.GetRootAs(body)
    kind = message.BodyType()
    value: object = None
    if kind in (WRITE, RECEIVE):
        union = message.Body()
        table = fb.Write() if kind == WRITE else fb.Receive()
        table.Init(union.Bytes, union.Pos)
        value = _bytes_of(table) if kind == WRITE else table.Most()
    return kind, message.Channel(), value


def write_frame(kind: int, channel: int, value: object = None) -> None:
    """value: the bytes of DATA, the text of FAILED, the truth of STATUS."""
    builder = flatbuffers.Builder(256)
    if kind == DATA:
        data = builder.CreateByteVector(value)
        fb.DataStart(builder)
        fb.DataAddData(builder, data)
        body = fb.DataEnd(builder)
    elif kind == FAILED:
        reason = builder.CreateString(value)
        fb.FailedStart(builder)
        fb.FailedAddReason(builder, reason)
        body = fb.FailedEnd(builder)
    elif kind == STATUS:
        fb.StatusStart(builder)
        fb.StatusAddConnected(builder, value)
        body = fb.StatusEnd(builder)
    else:  # an empty table
        start, end = {
            OPENED: (fb.OpenedStart, fb.OpenedEnd),
            WRITTEN: (fb.WrittenStart, fb.WrittenEnd),
        }[kind]
        start(builder)
        body = end(builder)
    fb.MessageStart(builder)
    fb.MessageAddChannel(builder, channel)
    fb.MessageAddBodyType(builder, kind)
    fb.MessageAddBody(builder, body)
    builder.Finish(fb.MessageEnd(builder), file_identifier=b"IVTN")
    message = builder.Output()
    sys.stdout.buffer.write(LENGTH.pack(len(message)) + message)
    sys.stdout.buffer.flush()


# --- The transports ------------------------------------------------------------------------------

RTC_CHANNEL_LABEL = "transport"
RTC_CHANNEL_ID = 0
SEND_HIGH_WATER = 1024 * 1024  # send() waits above this much queued data
RTC_ATTEMPT_SECONDS = 10.0  # leaves room for the WebSocket after it
RTC_RETRY_SECONDS = 300  # auto: after WebRTC fails, stay on the WebSocket this long
CONNECT_SECONDS = 20.0
RETRY_DELAYS = (0.5, 1, 2, 4, 8)  # then the last value repeats


class WebSocketTransport(Transport):
    kind = "websocket"

    def __init__(self, socket) -> None:
        self.socket = socket

    async def send(self, message: bytes) -> None:
        try:
            await self.socket.send(message)
        except ConnectionClosed as error:
            raise TransportClosed() from error

    async def recv(self) -> bytes:
        while True:
            try:
                data = await self.socket.recv()
            except ConnectionClosed as error:
                raise TransportClosed() from error
            if isinstance(data, bytes):  # text messages are not part of the protocol
                return data

    @property
    def buffered_amount(self) -> int:
        transport = getattr(self.socket, "transport", None)
        return transport.get_write_buffer_size() if transport else 0

    async def close(self) -> None:
        with contextlib.suppress(Exception):
            await self.socket.close()


class RtcTransport(Transport):
    """One ordered data channel, negotiated in advance, for the whole session."""

    kind = "webrtc"
    max_message_size = 60 * 1024  # SCTP messages are limited to 64 KiB

    def __init__(self, pc, channel) -> None:
        self.pc = pc
        self.channel = channel
        self.opened = asyncio.Event()
        self.inbox: asyncio.Queue[bytes | None] = asyncio.Queue()
        self.low = asyncio.Event()
        self.closed = False
        channel.on("open", self.opened.set)
        channel.on("message", self._on_message)
        channel.on("close", self._mark_closed)
        channel.on("bufferedamountlow", self.low.set)
        pc.on("connectionstatechange", self._on_state)

    async def send(self, message: bytes) -> None:
        while self.channel.bufferedAmount >= SEND_HIGH_WATER and not self.closed:
            self.low.clear()
            self.channel.bufferedAmountLowThreshold = SEND_HIGH_WATER - 1
            with contextlib.suppress(TimeoutError):  # several waiters share one threshold
                await asyncio.wait_for(self.low.wait(), 0.05)
        if self.closed or self.channel.readyState != "open":
            self._mark_closed()
            raise TransportClosed()
        self.channel.send(bytes(message))

    async def recv(self) -> bytes:
        message = await self.inbox.get()
        if message is None:
            self.inbox.put_nowait(None)  # keep raising on further calls
            raise TransportClosed()
        return message

    @property
    def buffered_amount(self) -> int:
        return self.channel.bufferedAmount

    async def close(self) -> None:
        self._mark_closed()
        with contextlib.suppress(Exception):
            await self.pc.close()

    def _on_message(self, message: object) -> None:
        if isinstance(message, bytes):
            self.inbox.put_nowait(message)

    def _on_state(self) -> None:
        if self.pc.connectionState in ("failed", "closed"):
            self._mark_closed()

    def _mark_closed(self) -> None:
        if not self.closed:
            self.closed = True
            self.inbox.put_nowait(None)
            self.low.set()


# --- The backend ---------------------------------------------------------------------------------


@stream_type("tcp-forward")
@dataclass
class TcpForward:
    port: int
    host: str = "127.0.0.1"


class Backend:
    """The address and the dialing of the backend."""

    def __init__(self, server: str, transport: str, verify_tls: bool) -> None:
        self.server = server.rstrip("/")
        self.transport = transport
        self.verify_tls = verify_tls
        self.rtc_retry_at = 0.0

    def _http(self, timeout: float = 15.0) -> httpx.AsyncClient:
        return httpx.AsyncClient(verify=self.verify_tls, timeout=timeout)

    async def resolve(self) -> None:
        """Takes the address that the server names as its backend, if it names one."""
        try:
            async with self._http() as http:
                response = await http.get(self.server + "/api/backend-ip")
            url = response.json().get("url") if response.status_code == 200 else None
        except (httpx.HTTPError, ValueError, AttributeError):
            return
        if isinstance(url, str) and url:
            self.server = url.rstrip("/")
            log.info("using the backend %s", self.server)

    async def dial(self, session_id: str) -> Transport:
        if self.transport != "websocket" and time.monotonic() >= self.rtc_retry_at:
            try:
                return await asyncio.wait_for(self._dial_rtc(session_id), RTC_ATTEMPT_SECONDS)
            except Exception as error:
                if self.transport == "webrtc":
                    log.warning("WebRTC failed: %r", error)
                    raise
                self.rtc_retry_at = time.monotonic() + RTC_RETRY_SECONDS
                log.info("WebRTC not available (%r), using WebSocket", error)
        return await self._dial_websocket()

    async def _dial_websocket(self) -> Transport:
        url = self.server.replace("http", "ws", 1) + "/api/v3/transport/ws"
        options = {}
        if url.startswith("wss://") and not self.verify_tls:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            context.check_hostname = False
            context.verify_mode = ssl.CERT_NONE
            options["ssl"] = context
        # The session has its own keepalive, and ADB traffic does not compress.
        socket = await open_websocket(
            url, open_timeout=10.0, ping_interval=None, compression=None, max_size=None, **options
        )
        return WebSocketTransport(socket)

    async def _dial_rtc(self, session_id: str) -> Transport:
        from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription

        # Host candidates only: with no list, aiortc asks a public STUN server.
        pc = RTCPeerConnection(RTCConfiguration(iceServers=[]))
        channel = pc.createDataChannel(
            RTC_CHANNEL_LABEL, ordered=True, negotiated=True, id=RTC_CHANNEL_ID
        )
        transport = RtcTransport(pc, channel)
        try:
            await pc.setLocalDescription(await pc.createOffer())
            async with self._http() as http:
                response = await http.post(
                    self.server + "/api/v3/transport/rtc/offer",
                    json={"session_id": session_id, "sdp": pc.localDescription.sdp},
                )
            if response.status_code != 200:  # 409: no free WebRTC slot
                raise TransportClosed(f"the offer was answered with {response.status_code}")
            await pc.setRemoteDescription(RTCSessionDescription(response.json()["sdp"], "answer"))
            await asyncio.wait_for(transport.opened.wait(), RTC_ATTEMPT_SECONDS)
        except BaseException:
            await transport.close()
            raise
        return transport


# --- The channels --------------------------------------------------------------------------------


class Channel:
    def __init__(self, number: int) -> None:
        self.number = number
        self.writes: asyncio.Queue[bytes | None] = asyncio.Queue()  # None: closed by the app
        self.wanted: asyncio.Queue[int] = asyncio.Queue()  # sizes of RECEIVE
        self.closed = False


class Tunnel:
    def __init__(self, backend: Backend, port: int) -> None:
        self.backend = backend
        self.port = port
        self.client: Client | None = None  # None between sessions
        self.connected = asyncio.Event()
        self.greeted = False  # the app takes a status from HELLO on
        self.channels: dict[int, Channel] = {}
        self.tasks: set[asyncio.Task] = set()  # asyncio alone does not keep them
        # One thread writes the output. A full pipe holds the caller back.
        self.output = ThreadPoolExecutor(max_workers=1)

    async def reply(self, channel: Channel, kind: int, value: object = None) -> None:
        if not channel.closed:
            loop = asyncio.get_running_loop()
            await loop.run_in_executor(self.output, write_frame, kind, channel.number, value)

    def tell_status(self) -> None:
        """Says whether the backend is reached. The app shows it."""
        if self.greeted:
            self.output.submit(write_frame, STATUS, 0, self.connected.is_set())

    def on_state(self, state: ClientState) -> None:
        """A dropped connection leaves the session, so PacketMux reports it here."""
        if state is ClientState.CONNECTED:
            self.connected.set()
        else:
            self.connected.clear()
        self.tell_status()

    async def stay_connected(self) -> None:
        """One session after the other, until the app ends the script.

        PacketMux dials again when a connection drops. A session that the server ended, or
        refused, gets a new one too: the app does not start the script again.
        """
        await self.backend.resolve()
        options = ClientOptions(connect_timeout=CONNECT_SECONDS, reconnect_backoff=RETRY_DELAYS)
        while True:
            try:
                client = await connect(self.backend.dial, options=options)
            except NoConnection as error:
                log.info("cannot connect (%s), still trying", error)
                continue
            except PacketMuxError as error:
                log.warning("connection refused: %r, still trying", error)
                await asyncio.sleep(RETRY_DELAYS[-1])
                continue
            self.client = client
            log.info("connected to %s", self.backend.server)
            client.on_state_change(self.on_state)
            self.on_state(client.state)
            await client.wait_closed()
            self.client = None
            self.on_state(ClientState.CLOSED)
            log.warning("the session ended (%r), starting a new one", client.close_error)
            await asyncio.sleep(RETRY_DELAYS[0])

    async def carry(self, channel: Channel) -> None:
        """One connection to the ADB server of the backend, from OPEN to CLOSE."""
        stream = None
        tasks: set[asyncio.Task] = set()
        try:
            await asyncio.wait_for(self.connected.wait(), CONNECT_SECONDS)
            if self.client is None:
                raise NoConnection()
            stream = await self.client.open_stream(TcpForward(port=self.port))
            await stream.wait_accepted()
            await self.reply(channel, OPENED)

            async def upward() -> None:
                while (data := await channel.writes.get()) is not None:
                    await stream.write(data)
                    await self.reply(channel, WRITTEN)
                await stream.send_eof()

            async def downward() -> None:
                left = b""  # of a chunk, over what was asked
                while True:
                    most = await channel.wanted.get()
                    left = left or await stream.read()
                    await self.reply(channel, DATA, left[:most])
                    if not left:
                        return
                    left = left[most:]

            up = asyncio.create_task(upward())
            tasks = {up, asyncio.create_task(downward())}
            pending = tasks
            while up in pending:  # the end of the stream still leaves the writes
                done, pending = await asyncio.wait(pending, return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
            if channel.closed:  # a reset at once could drop the last writes
                for task in tasks:
                    task.cancel()
                await asyncio.wait(tasks)
                async with asyncio.timeout(5):
                    while await stream.read():
                        pass
        except TimeoutError:  # no session in time; nothing to say once it is closed
            await self.reply(channel, FAILED, "not connected to the backend")
        except PacketMuxError as error:
            await self.reply(channel, FAILED, repr(error))
        finally:
            for task in tasks:
                task.cancel()
            if stream is not None and not stream.is_closed:
                stream.reset(Reason.OK)
            self.channels.pop(channel.number, None)

    def take(self, kind: int, number: int, value: object) -> None:
        if kind == HELLO:
            self.greeted = True
            self.tell_status()
        elif kind == OPEN:
            channel = self.channels[number] = Channel(number)
            task = asyncio.create_task(self.carry(channel))
            self.tasks.add(task)
            task.add_done_callback(self.tasks.discard)
        elif channel := self.channels.get(number):
            if kind == WRITE:
                channel.writes.put_nowait(value)
            elif kind == RECEIVE:
                channel.wanted.put_nowait(value)
            elif kind == CLOSE:
                # The writes before it still go out.
                channel.closed = True
                channel.writes.put_nowait(None)
                del self.channels[number]

    async def run(self) -> None:
        loop = asyncio.get_running_loop()
        ended = asyncio.Event()

        # A thread, because asyncio cannot read a plain stdin pipe on Windows.
        def read_input() -> None:
            while (frame := read_frame()) is not None:
                loop.call_soon_threadsafe(self.take, *frame)
            loop.call_soon_threadsafe(ended.set)

        threading.Thread(target=read_input, daemon=True).start()
        session = asyncio.create_task(self.stay_connected())
        session.add_done_callback(lambda _: ended.set())
        await ended.wait()  # the app closed the input, or the script failed
        session.cancel()
        for task in self.tasks:
            task.cancel()
        if self.client is not None:
            await self.client.close()
        with contextlib.suppress(asyncio.CancelledError):
            await session  # raises what ended it


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--server", default="http://127.0.0.1:7878", help="the backend's base URL")
    parser.add_argument("--transport", choices=["websocket", "webrtc", "auto"], default="websocket")
    parser.add_argument("--port", type=int, default=5037, help="the ADB server's port over there")
    parser.add_argument("--verify-tls", action="store_true", help="check the server's certificate")
    arguments = parser.parse_args()
    logging.basicConfig(stream=sys.stderr, level=logging.WARNING, format="%(message)s")
    log.setLevel(logging.INFO)
    backend = Backend(arguments.server, arguments.transport, arguments.verify_tls)
    asyncio.run(Tunnel(backend, arguments.port).run())


if __name__ == "__main__":
    main()
