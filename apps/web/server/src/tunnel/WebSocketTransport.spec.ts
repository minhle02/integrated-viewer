import {describe, it, expect, vi} from 'vitest';
import {TransportClosed, type Transport} from 'packetmux';
import {TRANSPORT_CHECKS, runTransportCheck} from 'packetmux/testing';
import {
  WS_CLOSED,
  WS_CLOSING,
  WS_OPEN,
  WebSocketTransport,
} from './WebSocketTransport';
import {FakeWebSocket, fakeWebSocketFactory} from './testing/FakeWebSocket';

const text = (value: string): Uint8Array => new TextEncoder().encode(value);
const decode = (value: Uint8Array): string => new TextDecoder().decode(value);
const flush = (): Promise<void> => Promise.resolve().then(() => undefined);

/** Opens a transport over a fake socket, returning both. */
async function connected(): Promise<{
  transport: WebSocketTransport;
  socket: FakeWebSocket;
}> {
  const {factory, last} = fakeWebSocketFactory({autoOpen: true});
  const transport = await WebSocketTransport.connect(
    'ws://host/api/v3/transport/ws',
    {factory},
  );
  return {transport, socket: last()};
}

describe('WebSocketTransport: connecting', () => {
  it('resolves once the socket opens', async () => {
    const {transport, socket} = await connected();
    expect(transport).toBeInstanceOf(WebSocketTransport);
    expect(socket.readyState).toBe(WS_OPEN);
  });

  it('passes the url through to the factory untouched', async () => {
    const {factory, last} = fakeWebSocketFactory({autoOpen: true});
    const url = 'wss://host/api/v3/transport/ws?token=secret';
    await WebSocketTransport.connect(url, {factory});
    expect(last().url).toBe(url);
  });

  it('sets binaryType to arraybuffer before the socket can deliver anything', async () => {
    const {socket} = await connected();
    // Set at construction time, not after the open event: a frame arriving with the default
    // 'blob' would be silently dropped.
    expect(socket.binaryTypeAtOpen).toBe('arraybuffer');
    expect(socket.binaryType).toBe('arraybuffer');
  });

  it('rejects when the socket errors during the handshake', async () => {
    const {factory, last} = fakeWebSocketFactory();
    const connecting = WebSocketTransport.connect('ws://host/ws', {factory});
    await flush();
    last().fail();
    await expect(connecting).rejects.toThrow(/failed to connect/);
    await expect(connecting).rejects.toThrow(TransportClosed);
  });

  it('rejects when the socket closes during the handshake', async () => {
    const {factory, last} = fakeWebSocketFactory();
    const connecting = WebSocketTransport.connect('ws://host/ws', {factory});
    await flush();
    last().serverClose(1006);
    await expect(connecting).rejects.toThrow(/closed during the handshake/);
  });

  it('rejects when the factory throws', async () => {
    const connecting = WebSocketTransport.connect('ws://host/ws', {
      factory: () => {
        throw new Error('blocked by policy');
      },
    });
    await expect(connecting).rejects.toThrow(/could not create the websocket/);
  });

  it('rejects when the socket never opens, and closes it', async () => {
    vi.useFakeTimers();
    try {
      const {factory, last} = fakeWebSocketFactory();
      const connecting = WebSocketTransport.connect('ws://host/ws', {
        factory,
        timeoutMs: 10_000,
      });
      const assertion = expect(connecting).rejects.toThrow(
        /did not open within 10000 ms/,
      );
      await vi.advanceTimersByTimeAsync(10_000);
      await assertion;
      // The half-open socket must not be left dangling, or a retry leaks one per attempt.
      expect(last().closeCalls).toHaveLength(1);
    } finally {
      vi.useRealTimers();
    }
  });

  it('does not reject after a successful open, even if the timeout would have fired', async () => {
    vi.useFakeTimers();
    try {
      const {factory, last} = fakeWebSocketFactory();
      const connecting = WebSocketTransport.connect('ws://host/ws', {
        factory,
        timeoutMs: 1_000,
      });
      await flush();
      last().acceptOpen();
      const transport = await connecting;
      await vi.advanceTimersByTimeAsync(5_000);
      await expect(transport.send(text('still open'))).resolves.toBeUndefined();
    } finally {
      vi.useRealTimers();
    }
  });

  it('accepts a socket that the factory hands back already open', async () => {
    const socket = new FakeWebSocket('ws://host/ws');
    socket.readyState = WS_OPEN;
    const transport = await WebSocketTransport.connect('ws://host/ws', {
      factory: () => socket,
    });
    await expect(transport.send(text('open'))).resolves.toBeUndefined();
  });

  it('rejects a socket that the factory hands back already closed', async () => {
    const socket = new FakeWebSocket('ws://host/ws');
    socket.readyState = WS_CLOSED;
    await expect(
      WebSocketTransport.connect('ws://host/ws', {factory: () => socket}),
    ).rejects.toThrow(/already closed/);
  });
});

describe('WebSocketTransport: sending', () => {
  it('sends each frame as its own message', async () => {
    const {transport, socket} = await connected();
    await transport.send(text('host:version'));
    await transport.send(new Uint8Array(10));
    expect(socket.sent.map((m) => m.length)).toEqual([12, 10]);
  });

  it('sends a view into a larger buffer without dragging the rest along', async () => {
    const {transport, socket} = await connected();
    const backing = new Uint8Array([9, 9, 1, 2, 3, 9]);
    await transport.send(backing.subarray(2, 5));
    expect(Array.from(socket.sent[0])).toEqual([1, 2, 3]);
  });

  it('reports the socket buffered amount', async () => {
    const {transport, socket} = await connected();
    socket.setBufferedAmount(1234);
    expect(transport.bufferedAmount).toBe(1234);
  });
});

describe('WebSocketTransport: receiving', () => {
  it('accepts a typed-array payload, honouring its byteOffset', async () => {
    const {transport, socket} = await connected();
    const backing = new Uint8Array([9, 1, 2, 9]);
    socket.deliverRaw(backing.subarray(1, 3));
    expect(Array.from(await transport.recv())).toEqual([1, 2]);
  });

  it('ignores text messages instead of feeding them to the decoder', async () => {
    const {transport, socket} = await connected();
    socket.deliverRaw('noise');
    socket.deliverRaw(undefined);
    socket.deliver(text('frame'));
    expect(decode(await transport.recv())).toBe('frame');
  });
});

describe('WebSocketTransport: closing', () => {
  it('closes the socket with 1000 on a local close, once', async () => {
    const {transport, socket} = await connected();
    await transport.close();
    await transport.close();
    expect(socket.closeCalls).toEqual([{code: 1000, reason: undefined}]);
  });

  it('treats code 1000 and 1001 from the peer as a clean close', async () => {
    for (const code of [1000, 1001]) {
      const {transport, socket} = await connected();
      socket.serverClose(code, '', true);
      const error = await transport.recv().catch((e: TransportClosed) => e);
      expect(error).toBeInstanceOf(TransportClosed);
      expect((error as TransportClosed).cause).toBeUndefined();
    }
  });

  it('names an abnormal close code', async () => {
    const {transport, socket} = await connected();
    socket.serverClose(1006, 'abnormal');
    const error = await transport.recv().catch((e: TransportClosed) => e);
    expect(((error as TransportClosed).cause as Error).message).toMatch(
      /1006.*abnormal/,
    );
  });

  it('reports a socket error, then ignores the close event that follows, as browsers do', async () => {
    const {transport, socket} = await connected();
    socket.fail();
    socket.serverClose(1006);
    const error = await transport.recv().catch((e: TransportClosed) => e);
    expect(((error as TransportClosed).cause as Error).message).toBe(
      'websocket error',
    );
  });

  it('does not call close on a socket that is already closing', async () => {
    const {transport, socket} = await connected();
    socket.startClosing();
    await transport.close();
    expect(socket.readyState).toBe(WS_CLOSING);
    expect(socket.closeCalls).toHaveLength(0);
  });
});

describe('WebSocketTransport: the PacketMux Transport contract', () => {
  /** Two transports whose fake sockets are wired to each other. */
  async function pair(): Promise<[Transport, Transport]> {
    const a = await connected();
    const b = await connected();
    const wire = (from: FakeWebSocket, to: FakeWebSocket): void => {
      from.onSend = (message): void => {
        from.flush();
        to.deliver(message);
      };
      from.onClosed = (): void => to.closeFromPeer();
    };
    wire(a.socket, b.socket);
    wire(b.socket, a.socket);
    return [a.transport, b.transport];
  }

  it.each(Object.keys(TRANSPORT_CHECKS))('passes %s', (name) =>
    runTransportCheck(name, pair),
  );
});
