# /// script
# requires-python = ">=3.12"
# dependencies = [
#   "aiortc>=1.18.1,<1.19",  # the class FrameTap uses its internals
#   "flatbuffers>=25.12.19",
#   "httpx>=0.28.1",
#   "websockets>=16.0",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-macosx_11_0_arm64.whl ; platform_machine == 'arm64' and sys_platform == 'darwin'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-manylinux_2_28_aarch64.whl ; platform_machine == 'aarch64' and sys_platform == 'linux'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-manylinux_2_28_x86_64.whl ; platform_machine == 'x86_64' and sys_platform == 'linux'",
#   "packetmux @ https://github.com/minhle02/packetmux/releases/download/v0.3.0/packetmux-0.3.0-py3-none-win_amd64.whl ; sys_platform == 'win32'",
# ]
# ///
"""The ADB server and the shared mirrors of a remote backend, offered to the app on stdin and stdout.

The tunnel is that of the v3 remote client: one PacketMux session, over WebSocket, WebRTC, or
WebRTC with a WebSocket fallback. Where the client listens on a local port, this speaks the wire of
docs/features/remote-adb/DESIGN.md and docs/features/shared-mirror/DESIGN.md, so nothing listens:

    [u32 length, little-endian] [a Message of modules/platform/schema/tunnel.fbs]

The mirrors need WebRTC: the video comes on media tracks of the same peer connection, and the
inputs go on a data channel of their own.

A channel of the service "mirror" has messages of modules/scrcpy/shared/schema/mirror.fbs inside.
tunnel_generated.py and mirror_generated.py beside this file are the schemas, as flatc writes them.

The script ends when its input ends. The error output goes to the plugin log.
"""

import argparse
import asyncio
import contextlib
import json
import logging
import queue
import signal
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
import mirror_generated as mb  # noqa: E402
import tunnel_generated as fb  # noqa: E402

log = logging.getLogger("tunnel")

# --- The wire ------------------------------------------------------------------------------------

LENGTH = struct.Struct("<I")

# app -> helper
HELLO, OPEN, WRITE = fb.Body.Hello, fb.Body.Open, fb.Body.Write
RECEIVE, CLOSE = fb.Body.Receive, fb.Body.Close
OPEN_SERVICE = fb.Body.OpenService
# helper -> app
OPENED, WRITTEN, DATA = fb.Body.Opened, fb.Body.Written, fb.Body.Data
FAILED, STATUS = fb.Body.Failed, fb.Body.Status
# both
PAYLOAD = fb.Body.Payload


def _bytes_of(table) -> bytes:
    """The bytes of the first field, a [ubyte], without a copy of each one."""
    offset = table._tab.Offset(4)
    if not offset:
        return b""
    start = table._tab.Vector(offset)
    return bytes(table._tab.Bytes[start : start + table._tab.VectorLen(offset)])


def _table(union, kind: type):
    """The table of a union member."""
    table = kind()
    table.Init(union.Bytes, union.Pos)
    return table


def read_frame() -> tuple[int, int, object] | None:
    """The next message of the app, or None at the end of the input.

    Its kind, its channel, and its value: the bytes of WRITE and PAYLOAD, the number of RECEIVE, the
    name of OPEN_SERVICE, else None.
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
    if kind == WRITE:
        value = _bytes_of(_table(message.Body(), fb.Write))
    elif kind == RECEIVE:
        value = _table(message.Body(), fb.Receive).Most()
    elif kind == PAYLOAD:
        value = _bytes_of(_table(message.Body(), fb.Payload))
    elif kind == OPEN_SERVICE:
        value = _table(message.Body(), fb.OpenService).Service().decode()
    return kind, message.Channel(), value


def write_frame(kind: int, channel: int, value: object = None) -> None:
    """value: the bytes of DATA and PAYLOAD, the text of FAILED, the truth of STATUS."""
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
    elif kind == PAYLOAD:
        data = builder.CreateByteVector(value)
        fb.PayloadStart(builder)
        fb.PayloadAddData(builder, data)
        body = fb.PayloadEnd(builder)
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


# --- The messages of the mirrors ------------------------------------------------------------------

MIRROR_SERVICE = "mirror"

# app -> helper
LIST_DISPLAYS, OPEN_MIRROR = mb.Body.ListDisplays, mb.Body.OpenMirror
MIRROR_INPUT, REQUEST_KEY_FRAME = mb.Body.MirrorInput, mb.Body.RequestKeyFrame
# helper -> app
DISPLAYS, MIRROR_STARTED = mb.Body.Displays, mb.Body.MirrorStarted
MIRROR_SIZED, MIRROR_PACKET = mb.Body.MirrorSized, mb.Body.MirrorPacket

ACTIONS = ("down", "up", "move")  # of TouchAction and of KeyAction


def _input_of(message) -> dict | None:
    """An input as the mirror channel has it, or None for a kind that is not known."""
    kind, union = message.InputType(), message.Input()
    if kind == mb.Input.Touch:
        touch = _table(union, mb.Touch)
        return {
            "type": "touch",
            "action": ACTIONS[touch.Action()],
            "pointerId": touch.PointerId(),
            "x": touch.X(),
            "y": touch.Y(),
            "videoWidth": touch.VideoWidth(),
            "videoHeight": touch.VideoHeight(),
        }
    if kind == mb.Input.Scroll:
        scroll = _table(union, mb.Scroll)
        return {
            "type": "scroll",
            "x": scroll.X(),
            "y": scroll.Y(),
            "videoWidth": scroll.VideoWidth(),
            "videoHeight": scroll.VideoHeight(),
            "dx": scroll.Dx(),
            "dy": scroll.Dy(),
            "buttons": scroll.Buttons(),
        }
    if kind == mb.Input.Key:
        key = _table(union, mb.Key)
        return {
            "type": "key",
            "action": ACTIONS[key.Action()],
            "keycode": key.Keycode(),
            "repeat": key.Repeat(),
            "meta": key.Meta(),
        }
    if kind == mb.Input.Text:
        return {"type": "text", "text": _table(union, mb.Text).Text().decode()}
    if kind == mb.Input.BackOrScreenOn:
        return {
            "type": "backOrScreenOn",
            "action": ACTIONS[_table(union, mb.BackOrScreenOn).Action()],
        }
    return None


def read_mirror_message(data: bytes) -> tuple[int, dict | None]:
    """The kind, and its fields as the mirror channel of the backend has them."""
    message = mb.Message.GetRootAs(data)
    kind = message.BodyType()
    fields = None
    if kind == LIST_DISPLAYS:
        fields = {"serial": _table(message.Body(), mb.ListDisplays).Serial().decode()}
    elif kind == OPEN_MIRROR:
        mirror = _table(message.Body(), mb.OpenMirror)
        fields = {"serial": mirror.Serial().decode(), "displayId": mirror.Display()}
    elif kind == MIRROR_INPUT:
        fields = _input_of(_table(message.Body(), mb.MirrorInput))
    return kind, fields


def _displays(builder, displays: list[dict]) -> int:
    tables = []
    for display in displays:
        device = builder.CreateString(display.get("device") or "")
        mb.DisplayStart(builder)
        mb.DisplayAddId(builder, display["id"])
        mb.DisplayAddWidth(builder, display.get("width", 0))
        mb.DisplayAddHeight(builder, display.get("height", 0))
        mb.DisplayAddDevice(builder, device)
        tables.append(mb.DisplayEnd(builder))
    mb.DisplaysStartDisplaysVector(builder, len(tables))
    for table in reversed(tables):
        builder.PrependUOffsetTRelative(table)
    vector = builder.EndVector()
    mb.DisplaysStart(builder)
    mb.DisplaysAddDisplays(builder, vector)
    return mb.DisplaysEnd(builder)


def mirror_message(kind: int, value) -> bytes:
    """value: the list of DISPLAYS, (name, width, height) of MIRROR_STARTED, (width, height) of
    MIRROR_SIZED, and (bytes, is key frame, microseconds) of MIRROR_PACKET."""
    builder = flatbuffers.Builder(256)
    if kind == DISPLAYS:
        body = _displays(builder, value)
    elif kind == MIRROR_STARTED:
        name = builder.CreateString(value[0])
        mb.MirrorStartedStart(builder)
        mb.MirrorStartedAddDeviceName(builder, name)
        mb.MirrorStartedAddWidth(builder, value[1])
        mb.MirrorStartedAddHeight(builder, value[2])
        body = mb.MirrorStartedEnd(builder)
    elif kind == MIRROR_SIZED:
        mb.MirrorSizedStart(builder)
        mb.MirrorSizedAddWidth(builder, value[0])
        mb.MirrorSizedAddHeight(builder, value[1])
        body = mb.MirrorSizedEnd(builder)
    else:  # MIRROR_PACKET
        data = builder.CreateByteVector(value[0])
        mb.MirrorPacketStart(builder)
        mb.MirrorPacketAddData(builder, data)
        mb.MirrorPacketAddKeyFrame(builder, value[1])
        mb.MirrorPacketAddPts(builder, value[2])
        body = mb.MirrorPacketEnd(builder)
    mb.MessageStart(builder)
    mb.MessageAddBodyType(builder, kind)
    mb.MessageAddBody(builder, body)
    builder.Finish(mb.MessageEnd(builder), file_identifier=b"IVMR")
    return bytes(builder.Output())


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

    def __init__(self, pc, channel, mirrors: "MirrorLink") -> None:
        self.pc = pc
        self.channel = channel
        self.mirrors = mirrors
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
            self.mirrors.lose()


# --- The mirrors ---------------------------------------------------------------------------------

MIRROR_CHANNEL_LABEL = "mirror"
MIRROR_CHANNEL_ID = 1
MIRROR_TRACKS = 2  # the mirrors that one connection can show at a time
MIRROR_WAIT_SECONDS = 10.0  # for the connection. Less than the limits of the app
MOVES_HIGH_WATER = 16 * 1024  # above this much queued input, the moves of a finger are dropped
VIDEO_HIGH_WATER = 4 * 1024 * 1024  # above this much video that the app did not take, it is dropped


class FrameTap(queue.Queue):
    """Takes the place of the queue in front of aiortc's decoder, and gives each frame away.

    aiortc puts H.264 frames in order, in Annex B, after the repair of lost packets. The app
    decodes them, so the decoder of aiortc gets only the None that ends it.
    """

    def __init__(self, on_frame) -> None:
        super().__init__()
        self.on_frame = on_frame

    def put(self, item, *args, **options) -> None:
        if item is None:
            super().put(None, *args, **options)
            return
        _, frame = item
        self.on_frame(frame.data, frame.timestamp * 1_000_000 // 90_000)


class Mirror:
    """One mirror of the app. Its video can come before the message that it started."""

    def __init__(self, number: int, track: int) -> None:
        self.number = number
        self.track = track
        self.started = False
        self.needs_key = True
        self.early: list[tuple[bytes, bool, int]] = []  # from a key frame on


class MirrorLink:
    """The mirrors on one peer connection. Made before its offer.

    The number of an app channel is the id of its messages. tell and fail of the Tunnel write to
    the app.
    """

    def __init__(self, pc, tunnel: "Tunnel") -> None:
        self.tell = tunnel.tell
        self.fail = tunnel.fail
        self.mirrors: dict[int, Mirror] = {}
        self.lists: set[int] = set()
        self.channel = pc.createDataChannel(
            MIRROR_CHANNEL_LABEL, ordered=True, negotiated=True, id=MIRROR_CHANNEL_ID
        )
        self.channel.on("message", self._on_message)
        self.channel.on("close", self.lose)
        self.receivers = [self._add_receiver(pc, track) for track in range(MIRROR_TRACKS)]

    def list_displays(self, number: int, fields: dict) -> None:
        self.lists.add(number)
        self._send("displays", number, fields)

    def open(self, number: int, fields: dict) -> None:
        used = {mirror.track for mirror in self.mirrors.values()}
        track = next((t for t in range(MIRROR_TRACKS) if t not in used), None)
        if track is None:
            self.fail(number, f"the tunnel can show {MIRROR_TRACKS} mirrors at a time")
            return
        self.mirrors[number] = Mirror(number, track)
        self._send("open", number, {"track": track, **fields})

    def input(self, number: int, value: dict) -> None:
        if number not in self.mirrors:
            return
        # A slow link must not show old moves one after the other.
        if value.get("action") == "move" and self.channel.bufferedAmount > MOVES_HIGH_WATER:
            return
        self._send("input", number, {"input": value})

    async def request_key_frame(self, number: int) -> None:
        if mirror := self.mirrors.get(number):
            receiver = self.receivers[mirror.track]
            for source in receiver.getSynchronizationSources():
                await receiver._send_rtcp_pli(source.source)

    def close(self, number: int) -> None:
        self.lists.discard(number)
        if self.mirrors.pop(number, None):
            self._send("close", number, {})

    def lose(self) -> None:
        """The connection is gone. Safe to call again."""
        numbers = [*self.mirrors, *self.lists]
        self.mirrors.clear()
        self.lists.clear()
        for number in numbers:
            self.fail(number, "the connection to the backend was lost")

    def _add_receiver(self, pc, track: int):
        receiver = pc.addTransceiver("video", direction="recvonly").receiver
        receiver._RTCRtpReceiver__decoder_queue = FrameTap(
            lambda data, pts: self._on_frame(track, data, pts)
        )
        return receiver

    def _send(self, kind: str, number: int, fields: dict) -> None:
        if self.channel.readyState == "open":
            self.channel.send(json.dumps({"type": kind, "id": number, **fields}))
        elif kind != "close":
            self.lose()

    def _on_frame(self, track: int, data: bytes, pts: int) -> None:
        mirror = next((m for m in self.mirrors.values() if m.track == track), None)
        if mirror is None:
            return
        is_key = _is_key_frame(data)
        if mirror.needs_key and not is_key:
            return
        mirror.needs_key = False
        packet = (data, is_key, pts)
        if mirror.started:
            self._pass_on(mirror, packet)
        else:
            # The track can still have the end of the mirror before: the last key frame counts.
            mirror.early = [packet] if is_key else [*mirror.early, packet]

    def _pass_on(self, mirror: Mirror, packet: tuple[bytes, bool, int]) -> None:
        if not self.tell(MIRROR_PACKET, mirror.number, packet):
            mirror.needs_key = True
            task = asyncio.ensure_future(self.request_key_frame(mirror.number))
            task.add_done_callback(lambda done: done.cancelled() or done.exception())

    def _on_message(self, text: object) -> None:
        try:
            message = json.loads(text)
            kind, number = message["type"], message["id"]
            if number in self.lists and kind in ("displays", "failed"):
                self.lists.discard(number)
                if kind == "displays":
                    self.tell(DISPLAYS, number, message["displays"])
                else:
                    self.fail(number, message["reason"])
            elif mirror := self.mirrors.get(number):
                self._on_mirror(mirror, kind, message)
        except (KeyError, TypeError, ValueError) as error:
            log.warning("a message of the mirror channel is not understood: %r", error)

    def _on_mirror(self, mirror: Mirror, kind: str, message: dict) -> None:
        if kind == "started":
            size = message["width"], message["height"]
            self.tell(MIRROR_STARTED, mirror.number, (message["deviceName"], *size))
            mirror.started = True
            early, mirror.early = mirror.early, []
            for packet in early:
                self._pass_on(mirror, packet)
        elif kind == "sized":
            self.tell(MIRROR_SIZED, mirror.number, (message["width"], message["height"]))
        elif kind == "stopped":
            del self.mirrors[mirror.number]
            self.fail(mirror.number, message["reason"])


def _is_key_frame(data: bytes) -> bool:
    """Whether an access unit in Annex B has a slice of an IDR picture."""
    at = data.find(b"\x00\x00\x01")
    while at >= 0 and at + 3 < len(data):
        kind = data[at + 3] & 0x1F
        if kind in (1, 5):  # the first slice tells the kind of the picture
            return kind == 5
        at = data.find(b"\x00\x00\x01", at + 3)
    return False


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
        self.tunnel: Tunnel | None = None  # what the mirrors write to
        self.mirrors: MirrorLink | None = None  # of the last dial; None: not WebRTC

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
        self.mirrors = None
        if self.transport != "websocket" and time.monotonic() >= self.rtc_retry_at:
            try:
                transport = await asyncio.wait_for(
                    self._dial_rtc(session_id), RTC_ATTEMPT_SECONDS
                )
                self.mirrors = transport.mirrors
                return transport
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

    async def _dial_rtc(self, session_id: str) -> RtcTransport:
        from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription

        # Host candidates only: with no list, aiortc asks a public STUN server.
        pc = RTCPeerConnection(RTCConfiguration(iceServers=[]))
        channel = pc.createDataChannel(
            RTC_CHANNEL_LABEL, ordered=True, negotiated=True, id=RTC_CHANNEL_ID
        )
        transport = RtcTransport(pc, channel, MirrorLink(pc, self.tunnel))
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
        self.asks: dict[int, asyncio.Task] = {}  # of the mirrors, until the backend is asked
        self.tasks: set[asyncio.Task] = set()  # asyncio alone does not keep them
        # One thread writes the output. A full pipe holds the caller back.
        self.output = ThreadPoolExecutor(max_workers=1)
        self.video_given = 0  # bytes, to the output thread
        self.video_written = 0  # bytes, which only that thread counts
        self.mirror_channels: set[int] = set()
        backend.tunnel = self

    async def reply(self, channel: Channel, kind: int, value: object = None) -> None:
        if not channel.closed:
            loop = asyncio.get_running_loop()
            await loop.run_in_executor(self.output, write_frame, kind, channel.number, value)

    def tell(self, kind: int, number: int, value: object) -> bool:
        """Writes for a mirror. False: a packet, which the app is too slow to take."""
        message = mirror_message(kind, value)
        if kind != MIRROR_PACKET:
            self.output.submit(write_frame, PAYLOAD, number, message)
            return True
        size = len(message)
        if self.video_given - self.video_written > VIDEO_HIGH_WATER:
            return False
        self.video_given += size

        def write() -> None:
            write_frame(PAYLOAD, number, message)
            self.video_written += size

        self.output.submit(write)
        return True

    def fail(self, number: int, reason: str) -> None:
        """Ends a channel of the mirrors."""
        self.mirror_channels.discard(number)
        self.output.submit(write_frame, FAILED, number, reason)

    async def ask(self, kind: int, number: int, fields: dict) -> None:
        """Asks the backend for the displays or for a mirror, once it is connected."""
        try:
            await asyncio.wait_for(self.connected.wait(), MIRROR_WAIT_SECONDS)
        except TimeoutError:
            self.fail(number, "not connected to the backend")
            return
        mirrors = self.backend.mirrors
        if mirrors is None:
            self.fail(
                number,
                "the shared mirror needs WebRTC, and the tunnel uses WebSocket. "
                "Set Transport to webrtc in the options of the plugin.",
            )
        elif kind == LIST_DISPLAYS:
            mirrors.list_displays(number, fields)
        else:
            mirrors.open(number, fields)

    def keep(self, coroutine) -> asyncio.Task:
        task = asyncio.create_task(coroutine)
        self.tasks.add(task)
        task.add_done_callback(self.tasks.discard)
        return task

    def take_of_mirror(self, number: int, data: bytes) -> None:
        kind, fields = read_mirror_message(data)
        mirrors = self.backend.mirrors
        if kind in (LIST_DISPLAYS, OPEN_MIRROR):
            task = self.asks[number] = self.keep(self.ask(kind, number, fields))
            task.add_done_callback(lambda _: self.asks.pop(number, None))
        elif mirrors is None:
            return  # it is lost already
        elif kind == MIRROR_INPUT and fields is not None:
            mirrors.input(number, fields)
        elif kind == REQUEST_KEY_FRAME:
            self.keep(mirrors.request_key_frame(number))

    def close_mirror(self, number: int) -> None:
        self.mirror_channels.discard(number)
        if number in self.asks:
            self.asks[number].cancel()
        elif self.backend.mirrors is not None:
            self.backend.mirrors.close(number)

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
            self.keep(self.carry(channel))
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
        elif kind == OPEN_SERVICE:
            if value == MIRROR_SERVICE:
                self.mirror_channels.add(number)
            else:
                self.fail(number, f"this helper has no service {value}")
        elif number in self.mirror_channels:
            if kind == PAYLOAD:
                self.take_of_mirror(number, value)
            elif kind == CLOSE:
                self.close_mirror(number)

    async def run(self) -> None:
        loop = asyncio.get_running_loop()
        ended = asyncio.Event()

        # A thread, because asyncio cannot read a plain stdin pipe on Windows.
        def read_input() -> None:
            while (frame := read_frame()) is not None:
                loop.call_soon_threadsafe(self.take, *frame)
            loop.call_soon_threadsafe(ended.set)

        threading.Thread(target=read_input, daemon=True).start()
        # The app asks a helper to end with a signal first. To close the connection matters: else the
        # backend keeps the mirrors for about 30 s. Windows has no such signal.
        with contextlib.suppress(NotImplementedError):
            loop.add_signal_handler(signal.SIGTERM, ended.set)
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
