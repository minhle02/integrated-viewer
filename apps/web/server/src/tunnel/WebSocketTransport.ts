/**
 * The session protocol over one WebSocket.
 *
 * A WebSocket already gives us the two properties the session layer needs from a transport:
 * message framing (one frame per message, so no length prefix) and ordered, reliable delivery.
 * What it does not give us is a drain event, so `PushTransport` polls `bufferedAmount`.
 *
 * The socket is injected through a factory so this file stays testable in the `node` environment
 * (`testing/FakeWebSocket.ts`) and so the interop test can hand in Node's global `WebSocket`.
 */
import {PushTransport, TransportClosed} from 'packetmux';

/** The slice of the `WebSocket` API this transport uses. */
export interface WebSocketLike {
  binaryType: 'blob' | 'arraybuffer';
  readonly readyState: number;
  readonly bufferedAmount: number;
  onopen: ((event: unknown) => void) | null;
  onmessage: ((event: {data: unknown}) => void) | null;
  onclose:
    | ((event: {code: number; reason: string; wasClean: boolean}) => void)
    | null;
  onerror: ((event: unknown) => void) | null;
  send(data: ArrayBufferLike | ArrayBufferView): void;
  close(code?: number, reason?: string): void;
}

export type WebSocketFactory = (url: string) => WebSocketLike;

export const WS_CONNECTING = 0;
export const WS_OPEN = 1;
export const WS_CLOSING = 2;
export const WS_CLOSED = 3;

/** Normal closure; the peer should not treat it as a failure. */
const CLOSE_NORMAL = 1000;
/** Going away — what a browser sends when the tab navigates. Also a clean close for us. */
const CLOSE_GOING_AWAY = 1001;

export interface WebSocketTransportOptions {
  /** Defaults to the global `WebSocket`. */
  factory?: WebSocketFactory;
  /** How long to wait for the socket to open. */
  timeoutMs?: number;
  /** Injected for tests; defaults to the global timer functions. */
  setTimeout?: (handler: () => void, timeoutMs: number) => unknown;
  clearTimeout?: (handle: unknown) => void;
}

export const DEFAULT_CONNECT_TIMEOUT_MS = 10_000;

function defaultFactory(url: string): WebSocketLike {
  if (typeof WebSocket === 'undefined') {
    throw new Error('no global WebSocket is available');
  }
  // The only cast in this file: the real API is wider than `WebSocketLike` and its event handler
  // signatures are nominally different, but structurally compatible for everything used here.
  return new WebSocket(url) as unknown as WebSocketLike;
}

export class WebSocketTransport extends PushTransport {
  private constructor(private readonly socket: WebSocketLike) {
    super();
    this.socket.onmessage = (event): void => this.receive(event.data);
    this.socket.onclose = (event): void => {
      this.handleClose(
        event.code === CLOSE_NORMAL || event.code === CLOSE_GOING_AWAY
          ? undefined
          : new TransportClosed(
              `websocket closed: code ${event.code}${event.reason ? ` (${event.reason})` : ''}`,
            ),
      );
    };
    this.socket.onerror = (): void => {
      this.handleClose(new TransportClosed('websocket error'));
    };
  }

  /**
   * Opens a WebSocket and resolves once it is ready to carry frames. Rejects with
   * `TransportClosed` if it fails or does not open within the timeout, so the caller can fall
   * back or retry without inspecting socket internals.
   */
  public static connect(
    url: string,
    options: WebSocketTransportOptions = {},
  ): Promise<WebSocketTransport> {
    const factory = options.factory ?? defaultFactory;
    const timeoutMs = options.timeoutMs ?? DEFAULT_CONNECT_TIMEOUT_MS;
    const setTimeoutFn = options.setTimeout ?? ((h, ms) => setTimeout(h, ms));
    const clearTimeoutFn =
      options.clearTimeout ?? ((handle) => clearTimeout(handle as number));

    return new Promise<WebSocketTransport>((resolve, reject) => {
      let socket: WebSocketLike;
      try {
        socket = factory(url);
      } catch (e) {
        reject(
          new TransportClosed('could not create the websocket', {cause: e}),
        );
        return;
      }
      // Must be set before the socket can deliver anything, or the first frame arrives as a Blob.
      socket.binaryType = 'arraybuffer';

      let settled = false;
      const timer = setTimeoutFn(() => {
        if (settled) return;
        settled = true;
        detach();
        try {
          socket.close();
        } catch {
          // Already gone.
        }
        reject(
          new TransportClosed(`websocket did not open within ${timeoutMs} ms`),
        );
      }, timeoutMs);

      const detach = (): void => {
        clearTimeoutFn(timer);
        socket.onopen = null;
        socket.onerror = null;
        socket.onclose = null;
      };

      const fail = (message: string): void => {
        if (settled) return;
        settled = true;
        detach();
        reject(new TransportClosed(message));
      };

      socket.onopen = (): void => {
        if (settled) return;
        settled = true;
        detach();
        // The transport installs its own handlers in the constructor, so nothing can slip through
        // between the open event and the first frame.
        resolve(new WebSocketTransport(socket));
      };
      socket.onerror = (): void => fail('websocket failed to connect');
      socket.onclose = (): void =>
        fail('websocket closed during the handshake');

      // A factory may hand back a socket that is already open (a reused connection in tests).
      if (socket.readyState === WS_OPEN) {
        socket.onopen?.(undefined);
      } else if (
        socket.readyState === WS_CLOSING ||
        socket.readyState === WS_CLOSED
      ) {
        fail('websocket was already closed');
      }
    });
  }

  public get bufferedAmount(): number {
    return this.socket.bufferedAmount;
  }

  protected sendMessage(message: Uint8Array): void {
    this.socket.send(message);
  }

  protected closeSource(): void {
    if (
      this.socket.readyState === WS_OPEN ||
      this.socket.readyState === WS_CONNECTING
    ) {
      this.socket.close(CLOSE_NORMAL);
    }
  }

  /**
   * Only binary messages carry frames. A text message means a peer (or a proxy) is speaking
   * something else; dropping it is safer than feeding the decoder bytes it will reject.
   */
  private receive(data: unknown): void {
    if (data instanceof ArrayBuffer) {
      this.handleMessage(new Uint8Array(data));
      return;
    }
    if (ArrayBuffer.isView(data)) {
      const view = data as ArrayBufferView;
      this.handleMessage(
        new Uint8Array(view.buffer, view.byteOffset, view.byteLength),
      );
    }
    // Strings and Blobs are ignored on purpose.
  }
}
