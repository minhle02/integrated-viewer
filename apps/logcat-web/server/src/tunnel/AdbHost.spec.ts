import {describe, expect, it, vi} from 'vitest';
import {
  Reason,
  Reject,
  Server,
  connect,
  type Client,
  type IncomingStream,
  type ParamsOf,
  type Stream,
} from 'packetmux';
import {MemoryNetwork} from 'packetmux/testing';
import {ADB_SERVER_PORT, AdbHost, TcpForward} from './AdbHost';
import {SessionManager} from './SessionManager';
import {FakeWebSocket} from './testing/FakeWebSocket';

const text = (value: string): Uint8Array => new TextEncoder().encode(value);
const decode = (value: Uint8Array): string => new TextDecoder().decode(value);
const forever = (): Promise<never> => new Promise(() => undefined);

type Target = ParamsOf<{port: 'int'; host: {type: 'string'; default: string}}>;
type Request = IncomingStream<Target>;

/** The backend's side of a stream. By default it accepts and stays quiet. */
type Backend = (stream: Stream) => Promise<void>;

/** A host over a real client and server, joined in memory. */
async function harness(
  backend: Backend = forever,
  beforeAccept: (request: Request) => Promise<void> = async () => undefined,
): Promise<{
  host: AdbHost;
  client: Client;
  network: MemoryNetwork;
  requests: Request[];
  streams: Stream[];
}> {
  const requests: Request[] = [];
  const streams: Stream[] = [];
  const server = new Server({
    handlers: [
      [
        TcpForward,
        async (request: Request): Promise<void> => {
          requests.push(request);
          await beforeAccept(request);
          const stream = request.accept();
          streams.push(stream);
          await backend(stream);
        },
      ],
    ],
  });
  const network = new MemoryNetwork(server);
  const client = await connect((sessionId) => network.dial(sessionId));
  return {host: new AdbHost(client), client, network, requests, streams};
}

const never = (): AbortSignal => new AbortController().signal;

describe('AdbHost: opening a connection', () => {
  it('opens one tcp-forward stream to port 5037 on the loopback', async () => {
    const {host, requests} = await harness();
    await host.open({signal: never()});
    expect(requests).toHaveLength(1);
    // Exactly what the backend's policy allows.
    expect(requests[0].kind).toBe('tcp-forward');
    expect(requests[0].params).toEqual({
      host: '127.0.0.1',
      port: ADB_SERVER_PORT,
    });
  });

  it('opens one stream per connection, on one link', async () => {
    const {host, requests, network} = await harness();
    await host.open({signal: never()});
    await host.open({signal: never()});
    expect(requests).toHaveLength(2);
    expect(network.links).toHaveLength(1);
  });

  it.each([
    [Reason.CONNECT_FAILED, 'the host cannot reach its ADB server'],
    [Reason.POLICY_DENIED, 'the host does not allow ADB connections'],
  ])('says why when the backend refuses (%i)', async (reason, message) => {
    const {host} = await harness(forever, async () => {
      throw new Reject(reason);
    });
    await expect(host.open({signal: never()})).rejects.toThrow(message);
  });

  it('says that the host cannot be reached', async () => {
    const manager = new SessionManager({
      wsUrlFor: () => 'ws://host/ws',
      mode: 'websocket',
      client: {connectTimeoutMs: 50, reconnectBackoffMs: [5]},
      deps: {
        webSocketFactory: (url) => {
          const socket = new FakeWebSocket(url);
          queueMicrotask(() => socket.serverClose(1006));
          return socket;
        },
      },
    });
    await expect(new AdbHost(manager).open({signal: never()})).rejects.toThrow(
      /^cannot reach the host: /,
    );
  });

  it('refuses an already aborted signal', async () => {
    const {host, requests} = await harness();
    await expect(host.open({signal: AbortSignal.abort()})).rejects.toThrow();
    expect(requests).toHaveLength(0);
  });

  it('drops the stream when aborted before the backend accepts', async () => {
    const {host, client, requests} = await harness(forever, forever);
    const controller = new AbortController();
    const opening = host.open({signal: controller.signal});
    await vi.waitFor(() => expect(requests).toHaveLength(1));

    controller.abort(new Error('given up'));

    await expect(opening).rejects.toThrow('given up');
    await vi.waitFor(() => expect(client.streams()).toEqual([]));
  });

  it('lets go at once while still connecting, and drops what opens later', async () => {
    const reset = vi.fn();
    let opened = (_stream: Stream): void => undefined;
    const host = new AdbHost({
      openStream: () =>
        new Promise<Stream>((resolve) => {
          opened = resolve;
        }),
    });
    const controller = new AbortController();
    const opening = host.open({signal: controller.signal});

    controller.abort(new Error('given up'));
    await expect(opening).rejects.toThrow('given up');

    opened({reset} as unknown as Stream);
    await vi.waitFor(() => expect(reset).toHaveBeenCalled());
  });
});

describe('AdbHost: a connection', () => {
  it('carries a request and its reply, and ends with the backend', async () => {
    const {host, client, streams} = await harness(async (stream) => {
      const request = await stream.read();
      expect(decode(request!)).toBe('000chost:version');
      await stream.write(text('OKAY00040029'));
      await stream.sendEof();
    });
    const connection = await host.open({signal: never()});

    await connection.write(text('000chost:version'));

    expect(decode((await connection.read({signal: never()}))!)).toBe(
      'OKAY00040029',
    );
    expect(await connection.read({signal: never()})).toBeNull();
    // Nothing closed it from here, and it is gone on both sides.
    await expect(streams[0].waitClosed()).resolves.toBe(Reason.OK);
    expect(client.streams()).toEqual([]);
  });

  it('keeps a large write whole', async () => {
    const chunks: Uint8Array[] = [];
    const {host} = await harness(async (stream) => {
      for await (const chunk of stream) {
        chunks.push(chunk);
      }
    });
    const payload = new Uint8Array(1024 * 1024).map((_, i) => i % 251);

    await (await host.open({signal: never()})).write(payload);

    await vi.waitFor(() =>
      expect(chunks.reduce((total, chunk) => total + chunk.length, 0)).toBe(
        payload.length,
      ),
    );
    let offset = 0;
    for (const chunk of chunks) {
      expect(chunk).toEqual(payload.subarray(offset, offset + chunk.length));
      offset += chunk.length;
    }
  });

  it('loses nothing when a read is aborted', async () => {
    const {host, streams} = await harness();
    const connection = await host.open({signal: never()});
    const controller = new AbortController();
    const reading = connection.read({signal: controller.signal});

    controller.abort(new Error('timed out'));
    await expect(reading).rejects.toThrow('timed out');

    await streams[0].write(text('late'));
    expect(decode((await connection.read({signal: never()}))!)).toBe('late');
  });

  it('says why when the connection is lost', async () => {
    const {host, network} = await harness();
    const connection = await host.open({signal: never()});
    const reading = connection.read({signal: never()});

    await network.links[0][0].breakConnection();

    await expect(reading).rejects.toThrow('the connection to the host was lost');
  });

  it('resets the stream on close, and ends a waiting read', async () => {
    const {host, streams} = await harness();
    const connection = await host.open({signal: never()});
    const reading = connection.read({signal: never()});

    connection.close();
    connection.close();

    await expect(reading).resolves.toBeNull();
    await expect(connection.read({signal: never()})).resolves.toBeNull();
    await expect(connection.write(text('x'))).rejects.toThrow();
    await expect(streams[0].waitClosed()).resolves.toBe(Reason.KILLED);
  });
});
