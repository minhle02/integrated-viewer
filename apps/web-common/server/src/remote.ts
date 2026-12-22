/**
 * An `IvRemote` over one WebSocket, as the example host of the Python SDK
 * (`sdk/python/examples/host.py`) speaks it. Binary messages are the engine's,
 * both ways. Text messages are the host's own API, as JSON:
 *
 *     -> {"ticket": "android-logs"}
 *     <- {"names": ["android-logs/log01", ...]}   or   {"error": "..."}
 *     -> {"list": "android-logs"}
 *     <- {"entries": [{"name": "...", "folder": false, "size": 1}]}
 *     -> {"save": ["android-logs/log01", ...]}
 *     <- {"url": "/remote/save/<token>"}
 *
 * The answer to a save is a link, which the browser fetches as a download: the
 * logs do not pass through the socket.
 *
 * The host is reached on the page's own origin, under `/remote`, as the ADB
 * backend is under `/api`: whatever serves the page forwards it.
 */
import type {IvRemote, IvRemoteEntry} from './IvRemote';

export const REMOTE_PATH = '/remote';

/** What of a WebSocket the remote uses, so that tests can give their own. */
export interface RemoteSocket {
  binaryType: string;
  readyState: number;
  send(data: string | Uint8Array): void;
  addEventListener(type: 'open' | 'close' | 'error', listener: () => void): void;
  addEventListener(
    type: 'message',
    listener: (event: {data: unknown}) => void,
  ): void;
}

const OPEN = 1;

/** What the host's text answers hold. */
interface Answer {
  names?: string[];
  entries?: IvRemoteEntry[];
  url?: string;
  error?: string;
}

/** Starts a download of `url` as a file named `fileName`. */
export type Download = (url: string, fileName: string) => void;

/** The browser's: a link that is clicked, and not shown. */
export const browserDownload: Download = (url, fileName) => {
  const link = document.createElement('a');
  link.href = url;
  link.download = fileName;
  link.style.display = 'none';
  document.body.append(link);
  link.click();
  link.remove();
};

/** The address of the host for the page at `pageUrl`. */
export function remoteUrl(pageUrl: string): string {
  const page = new URL(pageUrl);
  const socket = page.protocol === 'https:' ? 'wss:' : 'ws:';
  return `${socket}//${page.host}${REMOTE_PATH}`;
}

/** The ticket the page's address names, as `?ticket=`, if it names one. */
export function ticketOf(pageUrl: string): string | null {
  return new URL(pageUrl).searchParams.get('ticket') || null;
}

/**
 * A remote for the logs of `ticket`, connecting at once. Messages sent before
 * the socket is open wait for it.
 */
export function createRemote(
  ticket: string,
  socket: RemoteSocket,
  download: Download = browserDownload,
): IvRemote {
  socket.binaryType = 'arraybuffer';
  const waiting: Array<string | Uint8Array> = [];
  let receive: ((message: Uint8Array) => void) | null = null;
  let close: ((why: string) => void) | null = null;
  let closedWhy: string | null = null;
  // Answers of the host's API come in the order they were asked.
  const answers: Array<{
    resolve: (answer: Answer) => void;
    reject: (why: Error) => void;
  }> = [];

  const send = (data: string | Uint8Array) => {
    if (closedWhy !== null) return;
    if (socket.readyState === OPEN) socket.send(data);
    else waiting.push(data);
  };
  const lose = (why: string) => {
    if (closedWhy !== null) return;
    closedWhy = why;
    for (const answer of answers.splice(0)) answer.reject(new Error(why));
    close?.(why);
  };

  /** Sends a question of the host's API, and waits for its answer. */
  const ask = (question: object) =>
    new Promise<Answer>((resolve, reject) => {
      if (closedWhy !== null) {
        reject(new Error(closedWhy));
        return;
      }
      answers.push({resolve, reject});
      send(JSON.stringify(question));
    });

  socket.addEventListener('open', () => {
    for (const data of waiting.splice(0)) socket.send(data);
  });
  socket.addEventListener('message', ({data}) => {
    if (typeof data === 'string') {
      const answer = answers.shift();
      try {
        const parsed = JSON.parse(data) as Answer;
        if (typeof parsed.error === 'string') answer?.reject(new Error(parsed.error));
        else answer?.resolve(parsed);
      } catch (why) {
        answer?.reject(why instanceof Error ? why : new Error(String(why)));
      }
    } else if (data instanceof ArrayBuffer) {
      receive?.(new Uint8Array(data));
    }
  });
  socket.addEventListener('close', () => lose('the host closed the connection'));
  socket.addEventListener('error', () => lose('the host cannot be reached'));

  return {
    send: (message) => send(message),
    onReceive: (handler) => {
      receive = handler;
    },
    onClose: (handler) => {
      close = handler;
      if (closedWhy !== null) handler(closedWhy);
    },
    chooseFiles: () =>
      ask({ticket}).then((answer) => {
        if (!Array.isArray(answer.names)) throw new Error('the host gave no names');
        return answer.names;
      }),
    rootFolder: ticket,
    list: (folder) =>
      ask({list: folder}).then((answer) => {
        if (!Array.isArray(answer.entries)) throw new Error('the host gave no list');
        return answer.entries;
      }),
    save: (names, fileName) =>
      ask({save: names}).then((answer) => {
        if (typeof answer.url !== 'string') throw new Error('the host gave no download');
        download(answer.url, fileName);
      }),
  };
}
