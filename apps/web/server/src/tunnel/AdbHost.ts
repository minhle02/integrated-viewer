/**
 * Gives the viewer its connections to the ADB server. Each is one `tcp-forward`
 * stream of the shared session, pointed at the server's port on the backend
 * machine.
 *
 * Backpressure reaches the backend: while nothing reads a stream, PacketMux
 * grants it no more credit, the backend stops reading that ADB socket, and every
 * other stream carries on.
 */
import {
  NoConnection,
  Reason,
  SessionClosed,
  StreamReset,
  defineStream,
  type Client,
  type Stream,
} from 'packetmux';
import type {IvAdbHost, IvAdbStream} from '../IvAdbHost';

/** The only port the backend allows by default. */
export const ADB_SERVER_PORT = 5037;

/** Must match the backend's `tcp-forward` stream kind. */
export const TcpForward = defineStream('tcp-forward', {
  port: 'int',
  host: {type: 'string', default: '127.0.0.1'},
} as const);

/** A `Client`, or a `SessionManager` that keeps one. */
export type StreamOpener = Pick<Client, 'openStream'>;

const RESET_REASONS = new Map<number, string>([
  [Reason.TRANSPORT_LOST, 'the connection to the host was lost'],
  [Reason.CONNECT_FAILED, 'the host cannot reach its ADB server'],
  [Reason.POLICY_DENIED, 'the host does not allow ADB connections'],
]);

/** The viewer shows these to people. */
function readable(error: unknown): Error {
  const message = error instanceof Error ? error.message : String(error);
  let text = message;
  if (error instanceof StreamReset) {
    text =
      RESET_REASONS.get(error.code) ??
      `the host ended the connection (${message})`;
  } else if (error instanceof NoConnection) {
    text = `cannot reach the host: ${message}`;
  } else if (error instanceof SessionClosed) {
    text = `the host ended the session (${message})`;
  }
  return new Error(text, {cause: error});
}

class AdbStream implements IvAdbStream {
  private closed = false;

  constructor(private readonly stream: Stream) {}

  async read({signal}: {signal: AbortSignal}): Promise<Uint8Array | null> {
    if (this.closed) {
      return null;
    }
    try {
      const chunk = await this.stream.read({signal});
      if (chunk === null) {
        // The ADB server has finished, so this side does too. Otherwise the
        // stream stays half open, here and on the backend.
        await this.stream.sendEof().catch(() => undefined);
      }
      return chunk;
    } catch (error) {
      if (this.closed) {
        return null;
      }
      signal.throwIfAborted();
      throw readable(error);
    }
  }

  async write(bytes: Uint8Array): Promise<void> {
    try {
      await this.stream.write(bytes);
    } catch (error) {
      throw readable(error);
    }
  }

  close(): void {
    this.closed = true;
    this.stream.reset();
  }
}

export class AdbHost implements IvAdbHost {
  constructor(
    private readonly opener: StreamOpener,
    private readonly port: number = ADB_SERVER_PORT,
  ) {}

  async open({signal}: {signal: AbortSignal}): Promise<IvAdbStream> {
    signal.throwIfAborted();
    let stream: Stream | undefined;
    try {
      stream = await this.openStream(signal);
      // One round trip, so that a host without an ADB server fails here and not
      // at the first read.
      await stream.waitAccepted({signal});
    } catch (error) {
      stream?.reset();
      signal.throwIfAborted();
      throw readable(error);
    }
    return new AdbStream(stream);
  }

  /**
   * Opening may wait for the connection to the host, which the signal does not
   * stop. So the caller is let go at once, and a stream that opens late is
   * dropped.
   */
  private openStream(signal: AbortSignal): Promise<Stream> {
    const opening = this.opener.openStream(
      TcpForward({port: this.port}),
      undefined,
      {signal},
    );
    return new Promise<Stream>((resolve, reject) => {
      const abort = (): void => reject(signal.reason);
      signal.addEventListener('abort', abort, {once: true});
      opening.then(
        (stream) => {
          signal.removeEventListener('abort', abort);
          if (signal.aborted) {
            stream.reset();
          } else {
            resolve(stream);
          }
        },
        (error) => {
          signal.removeEventListener('abort', abort);
          reject(error);
        },
      );
    });
  }
}
