import {describe, it, expect, vi} from 'vitest';
import {
  Reason,
  Refuse,
  Server,
  SessionClosed,
  SessionNotFound,
  type Client,
  type ConnectRequest,
  type IncomingStream,
  type Stream,
} from 'packetmux';
import {
  RECEIVE_WINDOW_BYTES,
  RTC_COOLDOWN_MS,
  SessionManager,
  type SessionManagerConfig,
} from './SessionManager';
import {FakeWebSocket} from './testing/FakeWebSocket';
import {fakeRtc, fakeSignalling} from './testing/FakeRtc';
import {connectToServer} from './testing/connectToServer';

const FAST = {connectTimeoutMs: 300, reconnectBackoffMs: [5]};

async function echo(request: IncomingStream): Promise<void> {
  const stream = request.accept();
  for await (const chunk of stream) {
    await stream.write(chunk);
  }
}

/** A manager whose fake sockets reach a real PacketMux server, plus what it dialed. */
function harness(
  config: Partial<SessionManagerConfig> = {},
  serverOptions: {
    authorize?: (request: ConnectRequest) => Promise<unknown>;
    gracePeriodMs?: number;
  } = {},
): {
  manager: SessionManager;
  server: Server;
  sockets: FakeWebSocket[];
  urls: string[];
  network: {down: boolean};
} {
  const server = new Server({handlers: [['echo', echo]], ...serverOptions});
  const sockets: FakeWebSocket[] = [];
  const urls: string[] = [];
  const network = {down: false};
  const manager = new SessionManager({
    wsUrlFor: (sessionId) => `ws://host/ws?session=${sessionId}`,
    mode: 'websocket',
    client: FAST,
    ...config,
    deps: {
      webSocketFactory: (url) => {
        urls.push(url);
        const socket = new FakeWebSocket(url);
        queueMicrotask(() => {
          if (network.down) {
            socket.serverClose(1006);
            return;
          }
          sockets.push(socket);
          connectToServer(server, socket);
          socket.acceptOpen();
        });
        return socket;
      },
      ...config.deps,
    },
  });
  return {manager, server, sockets, urls, network};
}

async function roundTrip(manager: SessionManager): Promise<string> {
  const stream = await manager.openStream('echo');
  await stream.write(new TextEncoder().encode('hello'));
  return new TextDecoder().decode((await stream.read())!);
}

const untilConnected = (client: Client): Promise<void> =>
  vi.waitFor(() => expect(client.state).toBe('connected'));

describe('SessionManager: connecting', () => {
  it('connects on the first stream, and not before', async () => {
    const {manager, urls} = harness();
    expect(urls).toEqual([]);
    expect(await roundTrip(manager)).toBe('hello');
    expect(urls).toHaveLength(1);
  });

  it('opens exactly one socket for concurrent callers', async () => {
    // The viewer opens one stream per ADB connection, several of them at once.
    const {manager, sockets} = harness();
    await Promise.all([
      roundTrip(manager),
      roundTrip(manager),
      roundTrip(manager),
    ]);
    expect(sockets).toHaveLength(1);
  });

  it('rejects when there is no connection, and the next command tries again', async () => {
    const {manager, network, urls} = harness();
    network.down = true;
    await expect(manager.openStream('echo')).rejects.toThrow();
    const dials = urls.length;
    network.down = false;
    expect(await roundTrip(manager)).toBe('hello');
    expect(urls.length).toBeGreaterThan(dials);
  });

  it('leaves the session id to PacketMux', async () => {
    const {manager, urls} = harness();
    const client = await manager.ensureConnected();
    expect(urls).toEqual([`ws://host/ws?session=${client.sessionId}`]);
  });
});

describe('SessionManager: losing the connection', () => {
  it('reconnects to the same session and works again', async () => {
    const {manager, server, sockets, urls} = harness();
    const client = await manager.ensureConnected();
    await roundTrip(manager);
    const session = server.sessions()[0];

    sockets[0].serverClose(1006);
    await vi.waitFor(() => expect(sockets).toHaveLength(2));
    await untilConnected(client);

    expect(urls[1]).toBe(urls[0]);
    expect(server.sessions()).toEqual([session]);
    expect(await roundTrip(manager)).toBe('hello');
  });

  it('starts a new session when the server lost the old one', async () => {
    const {manager, server, sockets, network} = harness(
      {},
      {gracePeriodMs: 10},
    );
    const client = await manager.ensureConnected();

    network.down = true; // long enough for the server to give up on the session
    sockets[0].serverClose(1006);
    await vi.waitFor(() => expect(server.sessions()).toEqual([]));
    network.down = false;
    await vi.waitFor(() => expect(client.state).toBe('closed'));
    expect(client.closeError).toBeInstanceOf(SessionNotFound);

    expect(await roundTrip(manager)).toBe('hello');

    const next = await manager.ensureConnected();
    expect(next).not.toBe(client);
    expect(next.sessionId).not.toBe(client.sessionId);
  });

  it('stays closed when the server ended the session on purpose', async () => {
    const {manager, server, urls} = harness();
    const client = await manager.ensureConnected();

    await server.sessions()[0].close(Reason.AUTH_REVOKED);
    await vi.waitFor(() => expect(client.state).toBe('closed'));
    const dials = urls.length;

    await expect(manager.openStream('echo')).rejects.toThrow(SessionClosed);
    expect(urls).toHaveLength(dials);
  });

  it('reports a refused connection without retrying', async () => {
    const {manager, urls} = harness(
      {},
      {
        authorize: async () => {
          throw new Refuse(Reason.AUTH_REVOKED);
        },
      },
    );
    await expect(manager.ensureConnected()).rejects.toThrow(SessionClosed);
    expect(urls).toHaveLength(1);
  });
});

describe('SessionManager: dispose', () => {
  it('ends the session on the server at once', async () => {
    const {manager, server} = harness();
    await manager.ensureConnected();
    await manager.dispose();
    await vi.waitFor(() => expect(server.sessions()).toEqual([]));
  });

  it('refuses to open a stream afterwards', async () => {
    const {manager} = harness();
    await manager.dispose();
    await expect(manager.openStream('echo')).rejects.toThrow(SessionClosed);
  });

  it('stops a connect that is in progress', async () => {
    const {manager, network, urls} = harness({
      client: {connectTimeoutMs: 5_000},
    });
    network.down = true;
    const connecting = manager.ensureConnected();
    await vi.waitFor(() => expect(urls.length).toBeGreaterThan(0));

    await manager.dispose();

    await expect(connecting).rejects.toThrow();
    const dials = urls.length;
    await new Promise((resolve) => setTimeout(resolve, 30));
    expect(urls).toHaveLength(dials);
  });

  it('is idempotent', async () => {
    const {manager} = harness();
    await manager.ensureConnected();
    await manager.dispose();
    await expect(manager.dispose()).resolves.toBeUndefined();
  });
});

describe('SessionManager: WebRTC with a WebSocket fallback', () => {
  function rtcHarness(
    options: {
      status?: number;
      autoOpen?: boolean;
      now?: () => number;
      offerUrl?: boolean;
    } = {},
  ): ReturnType<typeof harness> & {
    rtc: ReturnType<typeof fakeRtc>;
    signalling: ReturnType<typeof fakeSignalling>;
  } {
    const server = new Server({handlers: [['echo', echo]]});
    const rtc = fakeRtc({autoGather: true, autoOpen: false});
    const signalling = fakeSignalling(() => ({status: options.status ?? 200}));
    const built = harness({
      mode: 'webrtc',
      rtcOfferUrlFor:
        options.offerUrl === false
          ? undefined
          : (id) => `http://host/rtc/offer?for=${id}`,
      rtcAttemptTimeoutMs: 20,
      deps: {
        createPeerConnection: (configuration) => {
          const peer = rtc.createPeerConnection(configuration);
          const setRemote = peer.setRemoteDescription.bind(peer);
          peer.setRemoteDescription = async (description): Promise<void> => {
            await setRemote(description);
            if (options.autoOpen !== false) {
              const channel = rtc.channel();
              connectToServer(server, channel);
              queueMicrotask(() => channel.open());
            }
          };
          return peer;
        },
        fetch: signalling.fetch,
        now: options.now,
      },
    });
    return {...built, server, rtc, signalling};
  }

  it('carries the session over WebRTC when the server accepts', async () => {
    const {manager, rtc, signalling, sockets} = rtcHarness();
    expect(await roundTrip(manager)).toBe('hello');
    expect(rtc.channel().sent.length).toBeGreaterThan(0);
    expect(sockets).toHaveLength(0); // no WebSocket was needed at all
    expect(signalling.calls).toHaveLength(1);
  });

  it('passes the session id to the signalling endpoint', async () => {
    const {manager, signalling} = rtcHarness();
    const client = await manager.ensureConnected();
    expect(signalling.calls[0].body.session_id).toBe(client.sessionId);
    expect(signalling.calls[0].url).toContain(client.sessionId);
  });

  it.each([
    ['the server has no free slot', {status: 409}],
    ['signalling is not offered', {status: 404}],
    ['the data channel never opens', {autoOpen: false}],
    ['no signalling url is configured', {offerUrl: false}],
  ])('falls back to the WebSocket when %s', async (_name, options) => {
    const {manager, sockets, urls} = rtcHarness(options);
    expect(await roundTrip(manager)).toBe('hello');
    expect(sockets).toHaveLength(1);
    expect(urls).toHaveLength(1);
  });

  it('does not try WebRTC again during the cooldown', async () => {
    let now = 1_000;
    const {manager, sockets, signalling} = rtcHarness({
      status: 409,
      now: () => now,
    });
    const client = await manager.ensureConnected();

    now += RTC_COOLDOWN_MS - 1;
    sockets[0].serverClose(1006);
    await vi.waitFor(() => expect(sockets).toHaveLength(2));
    await untilConnected(client);

    expect(signalling.calls).toHaveLength(1);
  });

  it('tries WebRTC again once the cooldown has passed', async () => {
    let now = 1_000;
    const {manager, sockets, signalling} = rtcHarness({
      status: 409,
      now: () => now,
    });
    const client = await manager.ensureConnected();

    now += RTC_COOLDOWN_MS;
    sockets[0].serverClose(1006);
    await vi.waitFor(() => expect(signalling.calls).toHaveLength(2));
    await untilConnected(client);
  });

  it('never tries WebRTC in websocket mode', async () => {
    const signalling = fakeSignalling(() => ({status: 200}));
    const {manager} = harness({
      rtcOfferUrlFor: () => 'http://host/rtc/offer',
      deps: {fetch: signalling.fetch},
    });
    await manager.ensureConnected();
    expect(signalling.calls).toHaveLength(0);
  });
});

describe('SessionManager: receive window', () => {
  it('lets the server send 2 MB on a stream nobody has read yet', async () => {
    const served: Stream[] = [];
    const server = new Server({
      handlers: [
        [
          'flood',
          async (request: IncomingStream): Promise<void> => {
            const stream = request.accept();
            served.push(stream);
            await stream.write(new Uint8Array(2 * RECEIVE_WINDOW_BYTES));
          },
        ],
      ],
    });
    const {manager} = harness({
      deps: {
        webSocketFactory: (url) => {
          const socket = new FakeWebSocket(url);
          queueMicrotask(() => {
            connectToServer(server, socket);
            socket.acceptOpen();
          });
          return socket;
        },
      },
    });

    const stream = await manager.openStream('flood');
    await new Promise((resolve) => setTimeout(resolve, 100));

    // The window in flight, and no more than the server's own send queue.
    const sent = served[0].info()!.bytesSent;
    expect(sent).toBeGreaterThanOrEqual(RECEIVE_WINDOW_BYTES);
    expect(sent).toBeLessThanOrEqual(RECEIVE_WINDOW_BYTES + 256 * 1024);
    stream.reset();
  });
});
