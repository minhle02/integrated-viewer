/**
 * Fake `RTCPeerConnection` / `RTCDataChannel` for the `node` test environment.
 *
 * Test doubles only — app code must never import this. Nothing here negotiates anything: the test
 * decides when gathering completes, when the channel opens, what the signalling endpoint answers,
 * and when the buffer drains. That is the only way to exercise the busy/unavailable/timeout paths,
 * which are exactly the ones that are hard to arrange against a real server.
 */
import type {
  RtcDataChannelInit,
  RtcDataChannelLike,
  RtcPeerConnectionLike,
  RtcReceiverLike,
} from '../WebRtcTransport';

export class FakeDataChannel implements RtcDataChannelLike {
  public binaryType = 'blob';
  public readyState: 'connecting' | 'open' | 'closing' | 'closed' =
    'connecting';
  public bufferedAmount = 0;
  public bufferedAmountLowThreshold = 0;

  public onopen: ((event: unknown) => void) | null = null;
  public onmessage: ((event: {data: unknown}) => void) | null = null;
  public onclose: ((event: unknown) => void) | null = null;
  public onerror: ((event: unknown) => void) | null = null;
  public onbufferedamountlow: ((event: unknown) => void) | null = null;

  /** Everything the transport sent, as copies. */
  public readonly sent: Uint8Array[] = [];
  public readonly sentTexts: string[] = [];
  public closeCalls = 0;
  public binaryTypeAtOpen: string | null = null;
  /** Hooks for wiring this channel to a peer. */
  public onSend: ((message: Uint8Array) => void) | null = null;
  public onClosed: (() => void) | null = null;

  constructor(
    public readonly label: string,
    public readonly init: RtcDataChannelInit,
  ) {}

  public send(data: string | ArrayBufferLike | ArrayBufferView): void {
    if (this.readyState !== 'open') {
      throw new Error('FakeDataChannel: send on a channel that is not open');
    }
    if (typeof data === 'string') {
      this.sentTexts.push(data);
      return;
    }
    const bytes = ArrayBuffer.isView(data)
      ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
      : new Uint8Array(data as ArrayBuffer);
    this.sent.push(bytes.slice());
    this.bufferedAmount += bytes.length;
    this.onSend?.(bytes.slice());
  }

  public close(): void {
    this.closeCalls += 1;
    if (this.readyState === 'closed') {
      return;
    }
    this.readyState = 'closed';
    this.onclose?.(undefined);
    this.onClosed?.();
  }

  /** Implements `Wire` from `testing/connectToServer.ts`. */
  public closeFromPeer(): void {
    this.close();
  }

  // --- test hooks ---------------------------------------------------------------------------

  public open(): void {
    this.readyState = 'open';
    this.binaryTypeAtOpen = this.binaryType;
    this.onopen?.(undefined);
  }

  public deliver(data: Uint8Array): void {
    this.onmessage?.({
      data: data.buffer.slice(
        data.byteOffset,
        data.byteOffset + data.byteLength,
      ),
    });
  }

  public deliverRaw(data: unknown): void {
    this.onmessage?.({data});
  }

  public fail(): void {
    this.onerror?.(new Error('fake data channel error'));
  }

  public setBufferedAmount(value: number): void {
    this.bufferedAmount = value;
  }

  /** Drains to `value` and fires the drain event, as a real channel does at its threshold. */
  public drainTo(value = 0): void {
    this.bufferedAmount = value;
    this.onbufferedamountlow?.(undefined);
  }
}

export interface FakePeerConnectionOptions {
  /** Complete ICE gathering as soon as the transport starts waiting. */
  autoGather?: boolean;
  /** Open the channel as soon as the remote description is applied. */
  autoOpen?: boolean;
  /** Throw from createOffer, to exercise the failure path. */
  failOffer?: boolean;
}

export class FakePeerConnection implements RtcPeerConnectionLike {
  public iceGatheringState: 'new' | 'gathering' | 'complete' = 'new';
  public localDescription: {type?: string; sdp?: string} | null = null;
  public remoteDescription: {type: string; sdp: string} | null = null;
  public connectionState = 'new';

  public onicegatheringstatechange: ((event: unknown) => void) | null = null;
  public onconnectionstatechange: ((event: unknown) => void) | null = null;

  /** The one of the session, which is the first one made. */
  public channel: FakeDataChannel | null = null;
  public readonly channels: FakeDataChannel[] = [];
  public readonly receivers: RtcReceiverLike[] = [];
  public closeCalls = 0;

  constructor(
    public readonly configuration: {iceServers: never[]},
    private readonly options: FakePeerConnectionOptions = {},
  ) {}

  public createDataChannel(
    label: string,
    init: RtcDataChannelInit,
  ): RtcDataChannelLike {
    const channel = new FakeDataChannel(label, init);
    this.channel ??= channel;
    this.channels.push(channel);
    return channel;
  }

  public addTransceiver(): {receiver: RtcReceiverLike} {
    const track = {id: `track ${this.receivers.length}`} as MediaStreamTrack;
    const receiver = {track, jitterBufferTarget: null};
    this.receivers.push(receiver);
    return {receiver};
  }

  public async createOffer(): Promise<{type?: string; sdp?: string}> {
    if (this.options.failOffer) {
      throw new Error('cannot create an offer');
    }
    return {type: 'offer', sdp: 'v=0\r\no=- fake offer\r\n'};
  }

  public async setLocalDescription(description: {
    type?: string;
    sdp?: string;
  }): Promise<void> {
    this.localDescription = description;
    this.iceGatheringState = 'gathering';
    if (this.options.autoGather) {
      queueMicrotask(() => this.completeGathering());
    }
  }

  public async setRemoteDescription(description: {
    type: string;
    sdp: string;
  }): Promise<void> {
    this.remoteDescription = description;
    if (this.options.autoOpen) {
      queueMicrotask(() => this.channels.forEach((channel) => channel.open()));
    }
  }

  public close(): void {
    this.closeCalls += 1;
    this.connectionState = 'closed';
  }

  // --- test hooks ---------------------------------------------------------------------------

  /** Finishes gathering, adding a host candidate to the local SDP. */
  public completeGathering(): void {
    this.iceGatheringState = 'complete';
    this.localDescription = {
      type: 'offer',
      sdp: `${this.localDescription?.sdp ?? ''}a=candidate:1 1 udp 2130706431 192.168.1.10 54321 typ host\r\n`,
    };
    this.onicegatheringstatechange?.(undefined);
  }

  public setConnectionState(state: string): void {
    this.connectionState = state;
    this.onconnectionstatechange?.(undefined);
  }
}

export interface FakeRtcHarness {
  createPeerConnection: (configuration: {
    iceServers: never[];
  }) => RtcPeerConnectionLike;
  peers: FakePeerConnection[];
  last: () => FakePeerConnection;
  channel: () => FakeDataChannel;
}

export function fakeRtc(
  options: FakePeerConnectionOptions = {},
): FakeRtcHarness {
  const peers: FakePeerConnection[] = [];
  const last = (): FakePeerConnection => peers[peers.length - 1];
  return {
    peers,
    last,
    channel: (): FakeDataChannel => {
      const channel = last()?.channel;
      if (!channel) throw new Error('no data channel has been created');
      return channel;
    },
    createPeerConnection: (configuration): RtcPeerConnectionLike => {
      const peer = new FakePeerConnection(configuration, options);
      peers.push(peer);
      return peer;
    },
  };
}

/** A `fetch` stand-in for the signalling endpoint. */
export function fakeSignalling(
  responder: (body: {session_id: string; sdp: string}) => {
    status?: number;
    sdp?: string;
    throws?: Error;
  },
): {
  fetch: typeof globalThis.fetch;
  calls: Array<{url: string; body: {session_id: string; sdp: string}}>;
} {
  const calls: Array<{url: string; body: {session_id: string; sdp: string}}> =
    [];
  const impl = async (url: unknown, init?: RequestInit): Promise<Response> => {
    const body = JSON.parse(String(init?.body ?? '{}')) as {
      session_id: string;
      sdp: string;
    };
    calls.push({url: String(url), body});
    const result = responder(body);
    if (result.throws) {
      throw result.throws;
    }
    const status = result.status ?? 200;
    return {
      ok: status >= 200 && status < 300,
      status,
      json: async () => ({sdp: result.sdp ?? 'v=0\r\no=- fake answer\r\n'}),
    } as Response;
  };
  return {fetch: impl as unknown as typeof globalThis.fetch, calls};
}
