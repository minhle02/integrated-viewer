/**
 * Owns the PacketMux client and decides how it reaches the backend. PacketMux does the handshake,
 * keepalive and reconnecting. What is left here, and matters to the ADB client above:
 *
 *  - **One dial for many callers.** the viewer opens one stream per ADB connection, and several may
 *    be asked for at once. They all wait on the same `connect`.
 *  - **The WebRTC-to-WebSocket fallback.** PacketMux only sees a Transport, so choosing one is the
 *    dial function's job.
 *  - **A new session when the backend lost the old one**, after a restart or a long outage.
 */
import {
  SessionClosed,
  SessionNotFound,
  connect,
  type Client,
  type ClientOptions,
  type Stream,
  type Transport,
} from 'packetmux';
import {WebSocketTransport, type WebSocketFactory} from './WebSocketTransport';
import {
  ICE_GATHERING_TIMEOUT_MS,
  RtcError,
  WebRtcTransport,
  type RtcPeerConnectionFactory,
  type RtcPeerExtension,
} from './WebRtcTransport';

/**
 * How long to stop trying WebRTC after it failed.
 *
 * With a single fixed UDP endpoint the server has exactly one WebRTC slot, so a second tab is
 * refused and would otherwise pay the full negotiation cost on every reconnect. The session still
 * works over the WebSocket throughout; this only decides how often it is worth asking again.
 */
export const RTC_COOLDOWN_MS = 5 * 60_000;

/**
 * How long a WebRTC attempt may take before the fallback takes over.
 *
 * This has to fit comfortably inside PacketMux's `connectTimeoutMs`, with room left for the
 * WebSocket dial that follows: the whole point of the fallback is that the stream waiting on it
 * still opens. `WebRtcTransport`'s own default is longer, which is right for a direct
 * caller but would here make the first stream fail at the very moment the fallback was supposed
 * to save it.
 */
export const RTC_ATTEMPT_TIMEOUT_MS = 5_000;

/**
 * How much the backend may send on one stream before the viewer has read it.
 *
 * A stream moves at most this much per round trip. PacketMux's default, 256 KiB,
 * would hold a log to about 5 MB/s at 50 ms.
 */
export const RECEIVE_WINDOW_BYTES = 2 * 1024 * 1024;

export interface SessionManagerDeps {
  /** Injected for tests; defaults to the global `WebSocket`. */
  webSocketFactory?: WebSocketFactory;
  /** Injected for tests; defaults to the global `RTCPeerConnection`. */
  createPeerConnection?: RtcPeerConnectionFactory;
  /** Injected for tests; defaults to the global `fetch`, used for WebRTC signalling. */
  fetch?: typeof globalThis.fetch;
  now?: () => number;
}

export interface SessionManagerConfig {
  /** Builds the WebSocket URL for a session id. The caller adds the auth token. */
  wsUrlFor: (sessionId: string) => string;
  /** Which transport to prefer. `webrtc` falls back to the WebSocket when it cannot be used. */
  mode: 'websocket' | 'webrtc';
  /** Signalling URL for WebRTC, token included. Required for `mode: 'webrtc'`. */
  rtcOfferUrlFor?: (sessionId: string) => string;
  /** How long a WebRTC attempt may take before falling back. */
  rtcAttemptTimeoutMs?: number;
  /** Also uses each WebRTC connection that the session gets. */
  rtcExtension?: RtcPeerExtension;
  client?: ClientOptions;
  deps?: SessionManagerDeps;
}

export class SessionManager {
  private client: Client | null = null;
  private connecting: Promise<Client> | null = null;
  private disposed = false;
  private rtcBlockedUntil: number | null = null;

  private readonly deps: SessionManagerDeps;
  private readonly now: () => number;
  private readonly disposal = new AbortController();

  constructor(private readonly config: SessionManagerConfig) {
    this.deps = config.deps ?? {};
    this.now = this.deps.now ?? Date.now;
  }

  /**
   * Opens a stream, connecting first if necessary. Rejects if no connection can be established
   * within the timeout — the caller reports that, and its next call tries again.
   */
  public async openStream(
    ...args: Parameters<Client['openStream']>
  ): Promise<Stream> {
    const client = await this.ensureConnected();
    return client.openStream(...args);
  }

  /** Resolves once there is a client. Concurrent callers share one dial. */
  public ensureConnected(): Promise<Client> {
    if (this.disposed) {
      return Promise.reject(new SessionClosed());
    }
    if (this.client?.state === 'closed') {
      // Anything else (revoked access, a session closed on purpose) must not quietly come back.
      if (!(this.client.closeError instanceof SessionNotFound)) {
        return Promise.reject(this.client.closeError ?? new SessionClosed());
      }
      this.client = null;
    }
    if (this.client !== null) {
      return Promise.resolve(this.client);
    }
    this.connecting ??= this.connect().finally(() => {
      this.connecting = null;
    });
    return this.connecting;
  }

  /** Ends the session and stops reconnecting. */
  public async dispose(): Promise<void> {
    if (this.disposed) {
      return;
    }
    this.disposed = true;
    this.disposal.abort();
    await this.client?.close();
  }

  private async connect(): Promise<Client> {
    this.client = await connect((sessionId) => this.dial(sessionId), {
      ...this.config.client,
      session: {
        receiveWindow: RECEIVE_WINDOW_BYTES,
        ...this.config.client?.session,
      },
      signal: this.disposal.signal,
    });
    return this.client;
  }

  /**
   * Dials the preferred transport, falling back to the WebSocket when WebRTC cannot be used.
   *
   * WebRTC is best effort by design: the server may have no free slot (one fixed UDP endpoint
   * means one peer), a corporate policy may block UDP or WebRTC outright, and Chrome hides local
   * addresses behind mDNS candidates the server may not resolve. None of that should cost the user
   * their ADB connection, so every failure falls through to the WebSocket, which always works.
   */
  private async dial(sessionId: string): Promise<Transport> {
    if (this.config.mode === 'webrtc' && this.shouldTryRtc()) {
      try {
        return await this.dialWebRtc(sessionId);
      } catch (e) {
        this.noteRtcFailure(e);
      }
    }
    return WebSocketTransport.connect(this.config.wsUrlFor(sessionId), {
      factory: this.deps.webSocketFactory,
      timeoutMs: this.config.client?.connectTimeoutMs,
    });
  }

  private dialWebRtc(sessionId: string): Promise<Transport> {
    const offerUrl = this.config.rtcOfferUrlFor?.(sessionId);
    if (!offerUrl) {
      return Promise.reject(
        new RtcError('no signalling url was configured for WebRTC'),
      );
    }
    const attemptTimeout =
      this.config.rtcAttemptTimeoutMs ?? RTC_ATTEMPT_TIMEOUT_MS;
    return WebRtcTransport.connect({
      offerUrl,
      sessionId,
      createPeerConnection: this.deps.createPeerConnection,
      extension: this.config.rtcExtension,
      fetch: this.deps.fetch,
      iceGatheringTimeoutMs: Math.min(ICE_GATHERING_TIMEOUT_MS, attemptTimeout),
      openTimeoutMs: attemptTimeout,
    });
  }

  private shouldTryRtc(): boolean {
    if (this.rtcBlockedUntil === null) {
      return true;
    }
    return this.now() >= this.rtcBlockedUntil;
  }

  private noteRtcFailure(error: unknown): void {
    const reason = error instanceof Error ? error.message : String(error);
    this.rtcBlockedUntil = this.now() + RTC_COOLDOWN_MS;
    console.info(
      `[adb] WebRTC unavailable (${reason}); using the WebSocket and retrying WebRTC in ${
        RTC_COOLDOWN_MS / 60_000
      } min`,
    );
  }
}
