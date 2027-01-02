/**
 * The session protocol over one WebRTC data channel.
 *
 * As the backend expects: ONE long-lived, ordered, reliable
 * channel carries every frame. The channel is pre-negotiated (same id on both sides), so there is
 * no channel-open handshake and no channel per stream — closing a channel resets its SCTP stream
 * and can cut off data still in flight, so the session layer never opens or closes channels once
 * the connection is up.
 *
 * Signalling is one HTTP round trip: offer in, answer out. The server does not trickle ICE, so the
 * offer must carry its candidates, which is why this waits for gathering before posting.
 *
 * `iceServers` is empty on purpose. There is no STUN and no TURN — host candidates only — because
 * the corporate network does not allow Google's public STUN, which is what the browser would
 * otherwise default to.
 */
import {PushTransport, TransportClosed} from 'packetmux';

/** The slice of `RTCPeerConnection` this transport uses. */
export interface RtcPeerConnectionLike {
  readonly iceGatheringState: 'new' | 'gathering' | 'complete';
  readonly localDescription: {type?: string; sdp?: string} | null;
  readonly connectionState?: string;
  onicegatheringstatechange: ((event: unknown) => void) | null;
  onconnectionstatechange: ((event: unknown) => void) | null;
  createDataChannel(
    label: string,
    options: RtcDataChannelInit,
  ): RtcDataChannelLike;
  addTransceiver(
    kind: 'video',
    options: {direction: 'recvonly'},
  ): {receiver: RtcReceiverLike};
  createOffer(): Promise<{type?: string; sdp?: string}>;
  setLocalDescription(description: {
    type?: string;
    sdp?: string;
  }): Promise<void>;
  setRemoteDescription(description: {type: string; sdp: string}): Promise<void>;
  close(): void;
}

/** The slice of `RTCRtpReceiver` the mirror uses. */
export interface RtcReceiverLike {
  readonly track: MediaStreamTrack;
  /** In ms. Not in every browser. */
  jitterBufferTarget?: number | null;
}

export interface RtcDataChannelInit {
  ordered: boolean;
  negotiated: boolean;
  id: number;
}

/** The slice of `RTCDataChannel` this transport uses. */
export interface RtcDataChannelLike {
  binaryType: string;
  readonly readyState: 'connecting' | 'open' | 'closing' | 'closed';
  readonly bufferedAmount: number;
  bufferedAmountLowThreshold: number;
  onopen: ((event: unknown) => void) | null;
  onmessage: ((event: {data: unknown}) => void) | null;
  onclose: ((event: unknown) => void) | null;
  onerror: ((event: unknown) => void) | null;
  onbufferedamountlow: ((event: unknown) => void) | null;
  send(data: string | ArrayBufferLike | ArrayBufferView): void;
  close(): void;
}

/**
 * Something else that uses the peer connection, such as the mirror. Called
 * before the offer: a media track that is added later needs a new one. Returns
 * what to call when the connection is over, which can also be before it opened.
 */
export type RtcPeerExtension = (pc: RtcPeerConnectionLike) => () => void;

export type RtcPeerConnectionFactory = (configuration: {
  iceServers: never[];
}) => RtcPeerConnectionLike;

/** Must match `RTC_CHANNEL_LABEL` and `RTC_CHANNEL_ID` on the backend. */
export const RTC_CHANNEL_LABEL = 'transport';
export const RTC_CHANNEL_ID = 0;

export const RTC_OFFER_PATH = '/api/v3/transport/rtc/offer';

/** The server does not trickle, so gathering has to finish before the offer is posted. */
export const ICE_GATHERING_TIMEOUT_MS = 3_000;
/** ICE, DTLS and SCTP all have to complete before the channel opens. */
export const RTC_OPEN_TIMEOUT_MS = 15_000;

/** Base class for every reason WebRTC could not be used. The caller falls back to the WebSocket. */
export class RtcError extends Error {
  constructor(message: string, options?: {cause?: unknown}) {
    super(message, options);
    this.name = 'RtcError';
  }
}

/** 409: the server has no free WebRTC slot. Expected with a single fixed UDP endpoint. */
export class RtcBusyError extends RtcError {
  constructor(message = 'the server has no free WebRTC slot') {
    super(message);
    this.name = 'RtcBusyError';
  }
}

/** The backend does not offer WebRTC signalling, or this browser has no WebRTC. */
export class RtcUnavailableError extends RtcError {
  constructor(
    message = 'WebRTC is not available',
    options?: {cause?: unknown},
  ) {
    super(message, options);
    this.name = 'RtcUnavailableError';
  }
}

/** 403: the token is not allowed to use this session. Not a reason to retry WebRTC. */
export class RtcAuthError extends RtcError {
  constructor(message = 'not authorised for this session') {
    super(message);
    this.name = 'RtcAuthError';
  }
}

export interface WebRtcConnectOptions {
  /** Full signalling URL, token included. */
  offerUrl: string;
  sessionId: string;
  createPeerConnection?: RtcPeerConnectionFactory;
  extension?: RtcPeerExtension;
  fetch?: typeof globalThis.fetch;
  iceGatheringTimeoutMs?: number;
  openTimeoutMs?: number;
  setTimeout?: (handler: () => void, timeoutMs: number) => unknown;
  clearTimeout?: (handle: unknown) => void;
}

function defaultPeerConnection(configuration: {
  iceServers: never[];
}): RtcPeerConnectionLike {
  if (typeof RTCPeerConnection === 'undefined') {
    throw new RtcUnavailableError('this browser has no RTCPeerConnection');
  }
  return new RTCPeerConnection(
    configuration,
  ) as unknown as RtcPeerConnectionLike;
}

export class WebRtcTransport extends PushTransport {
  /** SCTP messages are limited to 64 KiB, as on the backend. */
  public override maxMessageSize = 60 * 1024;

  private constructor(
    private readonly pc: RtcPeerConnectionLike,
    private readonly channel: RtcDataChannelLike,
    private readonly onOver: () => void,
  ) {
    super();
    this.channel.onmessage = (event): void => this.receive(event.data);
    this.channel.onclose = (): void =>
      this.handleClose(new TransportClosed('data channel closed'));
    this.channel.onerror = (): void =>
      this.handleClose(new TransportClosed('data channel error'));
    this.channel.onbufferedamountlow = (): void => this.handleBufferLow();
    this.pc.onconnectionstatechange = (): void => {
      const state = this.pc.connectionState;
      if (
        state === 'failed' ||
        state === 'closed' ||
        state === 'disconnected'
      ) {
        this.handleClose(new TransportClosed(`peer connection ${state}`));
      }
    };
  }

  /**
   * Negotiates a data channel and resolves once it is ready to carry frames. Every failure is an
   * `RtcError`, so the caller can fall back to the WebSocket without inspecting WebRTC internals.
   */
  public static async connect(
    options: WebRtcConnectOptions,
  ): Promise<WebRtcTransport> {
    const createPeerConnection =
      options.createPeerConnection ?? defaultPeerConnection;
    const fetchImpl = options.fetch ?? globalThis.fetch;
    const setTimeoutFn = options.setTimeout ?? ((h, ms) => setTimeout(h, ms));
    const clearTimeoutFn =
      options.clearTimeout ?? ((handle) => clearTimeout(handle as number));

    if (typeof fetchImpl !== 'function') {
      throw new RtcUnavailableError('no fetch is available for signalling');
    }

    let pc: RtcPeerConnectionLike;
    try {
      // No STUN, no TURN: host candidates only, same as the server.
      pc = createPeerConnection({iceServers: []});
    } catch (e) {
      if (e instanceof RtcError) throw e;
      throw new RtcUnavailableError('could not create a peer connection', {
        cause: e,
      });
    }

    let onOver = (): void => undefined;
    try {
      const channel = pc.createDataChannel(RTC_CHANNEL_LABEL, {
        ordered: true,
        negotiated: true,
        id: RTC_CHANNEL_ID,
      });
      channel.binaryType = 'arraybuffer';
      onOver = options.extension?.(pc) ?? onOver;

      const offer = await pc.createOffer();
      await pc.setLocalDescription(offer);
      await WebRtcTransport.waitForIceGathering(
        pc,
        options.iceGatheringTimeoutMs ?? ICE_GATHERING_TIMEOUT_MS,
        setTimeoutFn,
        clearTimeoutFn,
      );

      const sdp = pc.localDescription?.sdp ?? offer.sdp;
      if (!sdp) {
        throw new RtcError('the offer has no SDP');
      }

      const answer = await WebRtcTransport.exchange(
        fetchImpl,
        options.offerUrl,
        options.sessionId,
        sdp,
      );
      await pc.setRemoteDescription({type: 'answer', sdp: answer});

      await WebRtcTransport.waitForOpen(
        channel,
        options.openTimeoutMs ?? RTC_OPEN_TIMEOUT_MS,
        setTimeoutFn,
        clearTimeoutFn,
      );

      return new WebRtcTransport(pc, channel, onOver);
    } catch (e) {
      // Nothing half-open is left behind for the fallback to trip over.
      try {
        pc.close();
      } catch {
        // Already gone.
      }
      onOver();
      throw e instanceof RtcError
        ? e
        : new RtcError(String((e as Error)?.message ?? e), {cause: e});
    }
  }

  /** Posts the offer and returns the answer SDP, mapping every status to a typed error. */
  private static async exchange(
    fetchImpl: typeof globalThis.fetch,
    offerUrl: string,
    sessionId: string,
    sdp: string,
  ): Promise<string> {
    let response: Response;
    try {
      response = await fetchImpl(offerUrl, {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify({session_id: sessionId, sdp}),
      });
    } catch (e) {
      throw new RtcUnavailableError('could not reach the signalling endpoint', {
        cause: e,
      });
    }

    if (!response.ok) {
      switch (response.status) {
        case 409:
          // Expected when the server exposes a single UDP port: another tab or user has it.
          throw new RtcBusyError();
        case 403:
          throw new RtcAuthError();
        case 404:
        case 405:
        case 501:
          throw new RtcUnavailableError(
            'the backend does not offer WebRTC signalling',
          );
        default:
          throw new RtcError(
            `signalling failed with status ${response.status}`,
          );
      }
    }

    const body = (await response.json()) as {sdp?: string};
    if (!body?.sdp) {
      throw new RtcError('the signalling answer has no SDP');
    }
    return body.sdp;
  }

  /**
   * Waits for ICE gathering to finish, because the server does not trickle. On timeout it proceeds
   * with the candidates gathered so far rather than failing: a partial set still often connects,
   * and the open timeout below is the real deadline.
   */
  private static waitForIceGathering(
    pc: RtcPeerConnectionLike,
    timeoutMs: number,
    setTimeoutFn: (handler: () => void, ms: number) => unknown,
    clearTimeoutFn: (handle: unknown) => void,
  ): Promise<void> {
    if (pc.iceGatheringState === 'complete') {
      return Promise.resolve();
    }
    return new Promise<void>((resolve) => {
      let settled = false;
      const finish = (): void => {
        if (settled) return;
        settled = true;
        clearTimeoutFn(timer);
        pc.onicegatheringstatechange = null;
        resolve();
      };
      const timer = setTimeoutFn(finish, timeoutMs);
      pc.onicegatheringstatechange = (): void => {
        if (pc.iceGatheringState === 'complete') {
          finish();
        }
      };
    });
  }

  private static waitForOpen(
    channel: RtcDataChannelLike,
    timeoutMs: number,
    setTimeoutFn: (handler: () => void, ms: number) => unknown,
    clearTimeoutFn: (handle: unknown) => void,
  ): Promise<void> {
    if (channel.readyState === 'open') {
      return Promise.resolve();
    }
    if (channel.readyState === 'closing' || channel.readyState === 'closed') {
      // It died before we got here, so no event is coming: fail now rather than waiting out the
      // full open timeout, which would delay the fallback to the WebSocket by that long.
      return Promise.reject(
        new RtcError('the data channel closed before it opened'),
      );
    }
    return new Promise<void>((resolve, reject) => {
      let settled = false;
      const settle = (error?: Error): void => {
        if (settled) return;
        settled = true;
        clearTimeoutFn(timer);
        channel.onopen = null;
        channel.onclose = null;
        channel.onerror = null;
        error ? reject(error) : resolve();
      };
      const timer = setTimeoutFn(
        () =>
          settle(
            new RtcUnavailableError(
              `the data channel did not open within ${timeoutMs} ms`,
            ),
          ),
        timeoutMs,
      );
      channel.onopen = (): void => settle();
      channel.onclose = (): void =>
        settle(new RtcError('the data channel closed while connecting'));
      channel.onerror = (): void =>
        settle(new RtcError('the data channel failed while connecting'));
    });
  }

  public get bufferedAmount(): number {
    return this.channel.bufferedAmount;
  }

  /** The drain event wakes this early. `PushTransport` polls as well, in case limits differ. */
  public override waitBufferBelow(limit: number): Promise<void> {
    this.channel.bufferedAmountLowThreshold = Math.max(0, limit - 1);
    return super.waitBufferBelow(limit);
  }

  protected sendMessage(message: Uint8Array): void {
    this.channel.send(message);
  }

  /** The peer ended it, or the network did. */
  public override handleClose(error?: Error): void {
    super.handleClose(error);
    // PacketMux dials again. An old connection that came back to life would
    // still bring video.
    this.pc.close();
    this.onOver();
  }

  protected closeSource(): void {
    try {
      this.channel.close();
    } finally {
      this.pc.close();
      this.onOver();
    }
  }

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
    // Strings are ignored, as on the WebSocket.
  }
}
