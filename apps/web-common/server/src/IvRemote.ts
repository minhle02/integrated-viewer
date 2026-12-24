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
  /** The ticket's name: the root folder of `list`. Without it, no root. */
  rootFolder?: string;
  /** What is in a folder of the host: `rootFolder`, or one of its folders. */
  list?(folder: string): Promise<IvRemoteEntry[]>;
  /**
   * Starts a download of these files, one after another, as one file named
   * `fileName`. Resolves once it has started, rejects with why it cannot.
   */
  save?(names: string[], fileName: string): Promise<void>;
  /**
   * If `true`, the viewer acts as if the user pressed "Open files" once when
   * it starts: it calls `chooseFiles()` and shows the "put in order" dialog.
   * Any other value, or none, shows no dialog. The viewer reads it once.
   */
  openFilesAtStart?: boolean;
  /**
   * Shown at the left end of the menu bar, and in the title of the tab, such
   * as the name of the ticket. The viewer reads it once, at the start.
   */
  title?: string;
}

/** One entry of a folder of the host. */
export interface IvRemoteEntry {
  /** The whole name, as the engine opens it: `android-logs/log01`. */
  name: string;
  folder: boolean;
  /** In bytes, if the host knows it. */
  size?: number;
}

declare global {
  interface Window {
    ivRemote?: IvRemote;
    /**
     * The title of a page with no remote engine. `ivRemote.title` comes
     * first. The viewer reads it once, at the start.
     */
    ivTitle?: string;
  }
}
