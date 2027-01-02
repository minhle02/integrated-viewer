import {describe, it, expect, vi} from 'vitest';
import {TransportClosed, type Transport} from 'packetmux';
import {TRANSPORT_CHECKS, runTransportCheck} from 'packetmux/testing';
import {
  ICE_GATHERING_TIMEOUT_MS,
  RTC_CHANNEL_ID,
  RTC_CHANNEL_LABEL,
  RtcAuthError,
  RtcBusyError,
  RtcError,
  RtcUnavailableError,
  WebRtcTransport,
} from './WebRtcTransport';
import {
  fakeRtc,
  fakeSignalling,
  type FakeDataChannel,
  type FakeRtcHarness,
} from './testing/FakeRtc';

const text = (value: string): Uint8Array => new TextEncoder().encode(value);
const decode = (value: Uint8Array): string => new TextDecoder().decode(value);
const flush = (): Promise<void> => Promise.resolve().then(() => undefined);

const OFFER_URL = 'http://host:3000/api/v3/transport/rtc/offer?token=abc';

/** Connects with everything answering happily. */
async function connected(
  signalling = fakeSignalling(() => ({status: 200})),
): Promise<{
  transport: WebRtcTransport;
  rtc: FakeRtcHarness;
  signalling: typeof signalling;
}> {
  const rtc = fakeRtc({autoGather: true, autoOpen: true});
  const transport = await WebRtcTransport.connect({
    offerUrl: OFFER_URL,
    sessionId: 'sess-1',
    createPeerConnection: rtc.createPeerConnection,
    fetch: signalling.fetch,
  });
  return {transport, rtc, signalling};
}

describe('WebRtcTransport: negotiation', () => {
  it('connects', async () => {
    const {transport} = await connected();
    await expect(transport.send(text('open'))).resolves.toBeUndefined();
  });

  it('uses no STUN and no TURN', async () => {
    const {rtc} = await connected();
    // The corporate network does not allow Google's public STUN, which is what the browser would
    // default to if iceServers were omitted. The server is configured the same way.
    expect(rtc.last().configuration).toEqual({iceServers: []});
  });

  it('pre-negotiates the one channel the backend expects', async () => {
    const {rtc} = await connected();
    const channel = rtc.channel();
    // Must match what the backend negotiates; a mismatch means the
    // two sides never see each other's data.
    expect(channel.label).toBe(RTC_CHANNEL_LABEL);
    expect(channel.init).toEqual({
      ordered: true,
      negotiated: true,
      id: RTC_CHANNEL_ID,
    });
    expect(RTC_CHANNEL_LABEL).toBe('transport');
    expect(RTC_CHANNEL_ID).toBe(0);
  });

  it('sets binaryType to arraybuffer before the channel opens', async () => {
    const {rtc} = await connected();
    expect(rtc.channel().binaryTypeAtOpen).toBe('arraybuffer');
  });

  it('posts the offer with the session id to the signalling endpoint', async () => {
    const signalling = fakeSignalling(() => ({status: 200}));
    await connected(signalling);

    expect(signalling.calls).toHaveLength(1);
    expect(signalling.calls[0].url).toBe(OFFER_URL);
    expect(signalling.calls[0].body.session_id).toBe('sess-1');
    expect(signalling.calls[0].body.sdp).toContain('v=0');
  });

  it('waits for ICE gathering before posting, because the server does not trickle', async () => {
    const rtc = fakeRtc({autoOpen: true});
    const signalling = fakeSignalling(() => ({status: 200}));

    const connecting = WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    });
    await flush();
    // Gathering has not finished, so the offer must not have gone out yet.
    expect(signalling.calls).toHaveLength(0);

    rtc.last().completeGathering();
    await connecting;

    expect(signalling.calls).toHaveLength(1);
    // The posted SDP carries the candidate gathered in the meantime.
    expect(signalling.calls[0].body.sdp).toContain('typ host');
  });

  it('gives up waiting for gathering after the timeout and posts what it has', async () => {
    vi.useFakeTimers();
    try {
      const rtc = fakeRtc({autoOpen: true});
      const signalling = fakeSignalling(() => ({status: 200}));
      const connecting = WebRtcTransport.connect({
        offerUrl: OFFER_URL,
        sessionId: 'sess-1',
        createPeerConnection: rtc.createPeerConnection,
        fetch: signalling.fetch,
      });
      await flush();
      expect(signalling.calls).toHaveLength(0);

      // A partial candidate set often still connects, so this proceeds rather than failing.
      await vi.advanceTimersByTimeAsync(ICE_GATHERING_TIMEOUT_MS);
      await connecting;

      expect(signalling.calls).toHaveLength(1);
    } finally {
      vi.useRealTimers();
    }
  });

  it('applies the answer it was given', async () => {
    const signalling = fakeSignalling(() => ({
      status: 200,
      sdp: 'v=0\r\no=- the answer\r\n',
    }));
    const {rtc} = await connected(signalling);
    expect(rtc.last().remoteDescription).toEqual({
      type: 'answer',
      sdp: 'v=0\r\no=- the answer\r\n',
    });
  });

  it('skips the wait when gathering is already complete', async () => {
    const rtc = fakeRtc({autoGather: true, autoOpen: true});
    const signalling = fakeSignalling(() => ({status: 200}));
    await expect(
      WebRtcTransport.connect({
        offerUrl: OFFER_URL,
        sessionId: 'sess-1',
        createPeerConnection: rtc.createPeerConnection,
        fetch: signalling.fetch,
      }),
    ).resolves.toBeDefined();
  });
});

describe('WebRtcTransport: signalling failures map to typed errors', () => {
  async function connectWith(status: number): Promise<unknown> {
    const rtc = fakeRtc({autoGather: true, autoOpen: true});
    const signalling = fakeSignalling(() => ({status}));
    return WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    }).catch((e) => e);
  }

  it('maps 409 to RtcBusyError', async () => {
    // Expected whenever the server exposes a single UDP port: another tab already holds it.
    expect(await connectWith(409)).toBeInstanceOf(RtcBusyError);
  });

  it('maps 403 to RtcAuthError', async () => {
    expect(await connectWith(403)).toBeInstanceOf(RtcAuthError);
  });

  it.each([404, 405, 501])('maps %i to RtcUnavailableError', async (status) => {
    expect(await connectWith(status)).toBeInstanceOf(RtcUnavailableError);
  });

  it('maps any other status to a plain RtcError that names it', async () => {
    const error = (await connectWith(500)) as RtcError;
    expect(error).toBeInstanceOf(RtcError);
    expect(error.message).toContain('500');
  });

  it('maps a network failure to RtcUnavailableError', async () => {
    const rtc = fakeRtc({autoGather: true, autoOpen: true});
    const signalling = fakeSignalling(() => ({
      throws: new TypeError('Failed to fetch'),
    }));
    const error = await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    }).catch((e) => e);
    expect(error).toBeInstanceOf(RtcUnavailableError);
  });

  it('fails when the answer carries no SDP', async () => {
    const rtc = fakeRtc({autoGather: true, autoOpen: true});
    const signalling = fakeSignalling(() => ({status: 200, sdp: ''}));
    const error = await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    }).catch((e) => e);
    expect(error).toBeInstanceOf(RtcError);
  });

  it('reports RtcUnavailableError when there is no fetch at all', async () => {
    // The global has to be stubbed: leaving the option undefined falls through to the real one.
    vi.stubGlobal('fetch', undefined);
    try {
      const rtc = fakeRtc();
      const error = await WebRtcTransport.connect({
        offerUrl: OFFER_URL,
        sessionId: 'sess-1',
        createPeerConnection: rtc.createPeerConnection,
      }).catch((e) => e);
      expect(error).toBeInstanceOf(RtcUnavailableError);
    } finally {
      vi.unstubAllGlobals();
    }
  });

  it('reports RtcUnavailableError when the browser has no WebRTC', async () => {
    const error = await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: () => {
        throw new Error('RTCPeerConnection is not defined');
      },
      fetch: fakeSignalling(() => ({status: 200})).fetch,
    }).catch((e) => e);
    expect(error).toBeInstanceOf(RtcUnavailableError);
  });

  it('wraps an offer failure as an RtcError', async () => {
    const rtc = fakeRtc({failOffer: true});
    const error = await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: fakeSignalling(() => ({status: 200})).fetch,
    }).catch((e) => e);
    expect(error).toBeInstanceOf(RtcError);
  });

  it('closes the peer connection on every failure, leaving nothing half-open', async () => {
    const rtc = fakeRtc({autoGather: true, autoOpen: true});
    const signalling = fakeSignalling(() => ({status: 409}));
    await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    }).catch(() => undefined);

    // The fallback dials a WebSocket next; a dangling peer would hold the UDP port.
    expect(rtc.last().closeCalls).toBeGreaterThan(0);
  });

  it('times out when the channel never opens', async () => {
    vi.useFakeTimers();
    try {
      const rtc = fakeRtc({autoGather: true});
      const signalling = fakeSignalling(() => ({status: 200}));
      const connecting = WebRtcTransport.connect({
        offerUrl: OFFER_URL,
        sessionId: 'sess-1',
        createPeerConnection: rtc.createPeerConnection,
        fetch: signalling.fetch,
        openTimeoutMs: 15_000,
      }).catch((e) => e);
      await vi.advanceTimersByTimeAsync(15_000);

      const error = await connecting;
      // ICE can fail silently (a corporate policy blocking UDP); the timeout is the backstop.
      expect(error).toBeInstanceOf(RtcUnavailableError);
      expect((error as Error).message).toMatch(/did not open/);
    } finally {
      vi.useRealTimers();
    }
  });

  it('fails when the channel closes while connecting', async () => {
    const rtc = fakeRtc({autoGather: true});
    const signalling = fakeSignalling(() => ({status: 200}));
    const connecting = WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      fetch: signalling.fetch,
    }).catch((e) => e);
    await flush();
    await flush();
    rtc.channel().close();

    expect(await connecting).toBeInstanceOf(RtcError);
  });
});

describe('WebRtcTransport: carrying frames', () => {
  it('sends each frame as its own message', async () => {
    const {transport, rtc} = await connected();
    await transport.send(text('host:version'));
    await transport.send(new Uint8Array(10));
    expect(rtc.channel().sent.map((m) => m.length)).toEqual([12, 10]);
  });

  it('ignores a string message', async () => {
    const {transport, rtc} = await connected();
    rtc.channel().deliverRaw('not a frame');
    rtc.channel().deliver(text('frame'));
    expect(decode(await transport.recv())).toBe('frame');
  });

  it('refuses a message SCTP could not carry, and carries the largest PacketMux frame', async () => {
    const {transport} = await connected();
    expect(transport.maxMessageSize).toBeGreaterThanOrEqual(32_773);
    expect(transport.maxMessageSize).toBeLessThan(64 * 1024);
  });
});

describe('WebRtcTransport: backpressure', () => {
  it('reports the channel buffered amount', async () => {
    const {transport, rtc} = await connected();
    rtc.channel().setBufferedAmount(4096);
    expect(transport.bufferedAmount).toBe(4096);
  });

  it('wakes on the drain event, with the threshold just under the limit', async () => {
    const {transport, rtc} = await connected();
    const channel = rtc.channel();
    channel.setBufferedAmount(100_000);

    const waiting = transport.waitBufferBelow(1_000);
    expect(channel.bufferedAmountLowThreshold).toBe(999);

    channel.drainTo(0);
    await expect(waiting).resolves.toBeUndefined();
  });
});

describe('WebRtcTransport: closing', () => {
  it('closes the channel and the peer connection', async () => {
    const {transport, rtc} = await connected();
    await transport.close();
    await transport.close();
    expect(rtc.channel().closeCalls).toBeGreaterThan(0);
    expect(rtc.last().closeCalls).toBeGreaterThan(0);
  });

  it('reports a channel the peer closed', async () => {
    const {transport, rtc} = await connected();
    rtc.channel().close();
    await expect(transport.recv()).rejects.toThrow(TransportClosed);
  });

  it('reports a channel error', async () => {
    const {transport, rtc} = await connected();
    rtc.channel().fail();
    await expect(transport.recv()).rejects.toThrow(TransportClosed);
  });

  it.each(['failed', 'closed', 'disconnected'])(
    'treats peer connection state %s as a lost transport',
    async (state) => {
      const {transport, rtc} = await connected();
      rtc.last().setConnectionState(state);
      await expect(transport.recv()).rejects.toThrow(TransportClosed);
    },
  );

  it('ignores a benign connection state change', async () => {
    const {transport, rtc} = await connected();
    rtc.last().setConnectionState('connected');
    await expect(transport.send(text('still fine'))).resolves.toBeUndefined();
  });
});

describe('WebRtcTransport: the PacketMux Transport contract', () => {
  /** Two transports whose fake channels are wired to each other. */
  async function pair(): Promise<[Transport, Transport]> {
    const a = await connected();
    const b = await connected();
    const wire = (from: FakeDataChannel, to: FakeDataChannel): void => {
      from.onSend = (message): void => {
        from.setBufferedAmount(0);
        to.deliver(message);
      };
      from.onClosed = (): void => to.closeFromPeer();
    };
    wire(a.rtc.channel(), b.rtc.channel());
    wire(b.rtc.channel(), a.rtc.channel());
    return [a.transport, b.transport];
  }

  it.each(Object.keys(TRANSPORT_CHECKS))('passes %s', (name) =>
    runTransportCheck(name, pair),
  );
});

describe('WebRtcTransport: an extension', () => {
  async function extended(
    options: Parameters<typeof fakeRtc>[0],
  ): Promise<{rtc: FakeRtcHarness; over: () => number; transport: unknown}> {
    const rtc = fakeRtc(options);
    let over = 0;
    const transport = await WebRtcTransport.connect({
      offerUrl: OFFER_URL,
      sessionId: 'sess-1',
      createPeerConnection: rtc.createPeerConnection,
      extension: (pc) => {
        expect(rtc.last().localDescription).toBeNull();
        pc.addTransceiver('video', {direction: 'recvonly'});
        return () => void ++over;
      },
      fetch: fakeSignalling(() => ({status: 200})).fetch,
    }).catch((error: unknown) => error);
    return {rtc, over: () => over, transport};
  }

  it('adds to the connection before the offer, and hears when it is lost', async () => {
    const {rtc, over} = await extended({autoGather: true, autoOpen: true});
    expect(rtc.last().receivers).toHaveLength(1);
    expect(over()).toBe(0);
    rtc.last().setConnectionState('disconnected');
    expect(over()).toBeGreaterThan(0);
    expect(rtc.last().closeCalls).toBeGreaterThan(0);
  });

  it('hears when the connection is closed from here', async () => {
    const {over, transport} = await extended({autoGather: true, autoOpen: true});
    await (transport as WebRtcTransport).close();
    expect(over()).toBeGreaterThan(0);
  });

  it('hears when the connection never came', async () => {
    const {over, transport} = await extended({failOffer: true});
    expect(transport).toBeInstanceOf(RtcError);
    expect(over()).toBe(1);
  });
});
