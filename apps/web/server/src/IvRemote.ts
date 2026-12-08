/**
 * The viewer's connection to an engine that a host runs, for logs that are on
 * the host. The host site sets `window.ivRemote` before the viewer starts.
 * Without it, the viewer's engine runs in the page, on the user's files.
 *
 * The viewer never touches the network itself: how the messages travel, and
 * who may send them, is the site's to choose.
 */
export interface IvRemote {
  /** Sends one whole message of the engine. Does not wait. */
  send(message: Uint8Array): void;
  /** Each whole message from the engine, in order. Set once. */
  onReceive(handler: (message: Uint8Array) => void): void;
  /** The connection is lost, with why, for people. Set once. */
  onClose(handler: (why: string) => void): void;
  /** The names of the host's logs the user may open: the "Open" button. */
  chooseFiles(): Promise<string[]>;
}

declare global {
  interface Window {
    ivRemote?: IvRemote;
  }
}
