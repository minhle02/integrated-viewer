/**
 * A `WebSocket` stand-in for the `node` test environment.
 *
 * Test double only — app code must never import this. It exposes the handful of members
 * `WebSocketTransport` uses plus test hooks (`acceptOpen`, `deliver`, `serverClose`,
 * `setBufferedAmount`), so a spec can drive every socket lifecycle it needs without a server.
 */
import {
  WS_CLOSED,
  WS_CLOSING,
  WS_CONNECTING,
  WS_OPEN,
  type WebSocketLike,
} from '../WebSocketTransport';

export class FakeWebSocket implements WebSocketLike {
  public binaryType: 'blob' | 'arraybuffer' = 'blob';
  public readyState: number = WS_CONNECTING;
  public bufferedAmount = 0;

  public onopen: ((event: unknown) => void) | null = null;
  public onmessage: ((event: {data: unknown}) => void) | null = null;
  public onclose:
    | ((event: {code: number; reason: string; wasClean: boolean}) => void)
    | null = null;
  public onerror: ((event: unknown) => void) | null = null;

  /** Everything the transport sent, as copies. */
  public readonly sent: Uint8Array[] = [];
  /** Arguments of every `close()` call made by the transport. */
  public readonly closeCalls: Array<{code?: number; reason?: string}> = [];
  /** The binaryType at the moment the socket opened, to prove it was set before any message. */
  public binaryTypeAtOpen: string | null = null;
  /** Hooks for wiring this socket to a peer. */
  public onSend: ((message: Uint8Array) => void) | null = null;
  public onClosed: (() => void) | null = null;

  constructor(public readonly url: string) {}

  // --- the WebSocketLike surface ------------------------------------------------------------

  public send(data: ArrayBufferLike | ArrayBufferView): void {
    if (this.readyState !== WS_OPEN) {
      throw new Error('FakeWebSocket: send on a socket that is not open');
    }
    const bytes = ArrayBuffer.isView(data)
      ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
      : new Uint8Array(data as ArrayBuffer);
    this.sent.push(bytes.slice());
    this.bufferedAmount += bytes.length;
    this.onSend?.(bytes.slice());
  }

  public close(code?: number, reason?: string): void {
    this.closeCalls.push({code, reason});
    if (this.readyState === WS_CLOSED) {
      return;
    }
    this.readyState = WS_CLOSED;
    this.onclose?.({code: code ?? 1000, reason: reason ?? '', wasClean: true});
    this.onClosed?.();
  }

  // --- test hooks ---------------------------------------------------------------------------

  /** Completes the handshake. */
  public acceptOpen(): void {
    this.readyState = WS_OPEN;
    this.binaryTypeAtOpen = this.binaryType;
    this.onopen?.(undefined);
  }

  /** Delivers one binary message, as a real socket does with `binaryType = 'arraybuffer'`. */
  public deliver(data: Uint8Array): void {
    this.onmessage?.({
      data: data.buffer.slice(
        data.byteOffset,
        data.byteOffset + data.byteLength,
      ),
    });
  }

  /** Delivers a raw payload of any shape, to test what the transport ignores. */
  public deliverRaw(data: unknown): void {
    this.onmessage?.({data});
  }

  /** The peer or the network closed the socket. */
  public serverClose(code = 1006, reason = '', wasClean = false): void {
    if (this.readyState === WS_CLOSED) {
      return;
    }
    this.readyState = WS_CLOSED;
    this.onclose?.({code, reason, wasClean});
    this.onClosed?.();
  }

  /** A transport-level error, which browsers deliver before the close event. */
  public fail(): void {
    this.onerror?.(new Error('fake websocket error'));
  }

  /** Implements `Wire` from `testing/connectToServer.ts`. */
  public closeFromPeer(): void {
    this.serverClose(1000, '', true);
  }

  public startClosing(): void {
    this.readyState = WS_CLOSING;
  }

  public setBufferedAmount(value: number): void {
    this.bufferedAmount = value;
  }

  /** Pretends the socket flushed everything it had queued. */
  public flush(): void {
    this.bufferedAmount = 0;
  }
}

/**
 * A factory that records the sockets it hands out, so a spec can reach the one under test.
 * `autoOpen` completes the handshake synchronously, which is what most specs want.
 */
export function fakeWebSocketFactory(options: {autoOpen?: boolean} = {}): {
  factory: (url: string) => FakeWebSocket;
  sockets: FakeWebSocket[];
  last: () => FakeWebSocket;
} {
  const sockets: FakeWebSocket[] = [];
  return {
    factory: (url: string): FakeWebSocket => {
      const socket = new FakeWebSocket(url);
      sockets.push(socket);
      if (options.autoOpen) {
        // After the caller has installed its handlers.
        queueMicrotask(() => socket.acceptOpen());
      }
      return socket;
    },
    sockets,
    last: (): FakeWebSocket => {
      if (sockets.length === 0) {
        throw new Error('no FakeWebSocket has been created yet');
      }
      return sockets[sockets.length - 1];
    },
  };
}
