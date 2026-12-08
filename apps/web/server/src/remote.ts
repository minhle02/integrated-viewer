/**
 * An `IvRemote` over one WebSocket, as the example host of the Python SDK
 * (`sdk/python/examples/host.py`) speaks it. Binary messages are the engine's,
 * both ways. Text messages are the host's own API, as JSON:
 *
 *     -> {"ticket": "android-logs"}
 *     <- {"names": ["android-logs/log01", ...]}   or   {"error": "..."}
 *
 * The host is reached on the page's own origin, under `/remote`, as the ADB
 * backend is under `/api`: whatever serves the page forwards it.
 */
import type {IvRemote} from './IvRemote';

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
): IvRemote {
  socket.binaryType = 'arraybuffer';
  const waiting: Array<string | Uint8Array> = [];
  let receive: ((message: Uint8Array) => void) | null = null;
  let close: ((why: string) => void) | null = null;
  let closedWhy: string | null = null;
  // Answers of the host's API come in the order they were asked.
  const answers: Array<{
    resolve: (names: string[]) => void;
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

  socket.addEventListener('open', () => {
    for (const data of waiting.splice(0)) socket.send(data);
  });
  socket.addEventListener('message', ({data}) => {
    if (typeof data === 'string') {
      const answer = answers.shift();
      try {
        const parsed = JSON.parse(data) as {names?: string[]; error?: string};
        if (Array.isArray(parsed.names)) answer?.resolve(parsed.names);
        else answer?.reject(new Error(parsed.error ?? 'the host gave no names'));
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
      new Promise<string[]>((resolve, reject) => {
        if (closedWhy !== null) {
          reject(new Error(closedWhy));
          return;
        }
        answers.push({resolve, reject});
        send(JSON.stringify({ticket}));
      }),
  };
}
