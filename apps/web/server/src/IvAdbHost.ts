/**
 * All the viewer knows of the network. The host site sets `window.ivAdbHost`
 * before the viewer starts. Without it, the viewer works with files only.
 * Another site that serves the viewer sets its own.
 */

/** One connection to an ADB server. */
export interface IvAdbStream {
  /**
   * The next bytes, or null once the connection is over. Rejects, with the
   * reason, if it was lost. Aborting rejects with the signal's reason, and
   * loses nothing.
   */
  read(options: {signal: AbortSignal}): Promise<Uint8Array | null>;
  /**
   * Resolves once the bytes are taken. They must not change before that. The
   * viewer gives up after 10 s, and closes the connection.
   */
  write(bytes: Uint8Array): Promise<void>;
  /** Drops the connection. A waiting read resolves to null. */
  close(): void;
}

export interface IvAdbHost {
  /** One new connection to the ADB server. Rejects with the reason, for people. */
  open(options: {signal: AbortSignal}): Promise<IvAdbStream>;
}

declare global {
  interface Window {
    ivAdbHost?: IvAdbHost;
  }
}
