/**
 * The Worker of the example plugin remote-logs (`sdk/lua/examples/remote-logs`).
 * It runs here with a socket, a `fetch` and an OPFS that the test plays. The
 * last case is against the example host, and is skipped unless
 * `IV_REMOTE_URL` is set:
 *
 *     IV_REMOTE_URL=http://localhost:8765 IV_REMOTE_TICKET=android-logs npm test
 */
import {readFileSync} from 'node:fs';
import {describe, expect, it, vi} from 'vitest';

const SCRIPT = readFileSync(
  new URL(
    '../../../../sdk/lua/examples/remote-logs/bin/remote.js',
    import.meta.url,
  ),
  'utf8',
);

/** A socket that the test drives. `onSend` plays the server. */
class FakeSocket {
  static last: FakeSocket;
  static onSend: (socket: FakeSocket, data: string | Uint8Array) => void;
  binaryType = 'blob';
  sent: Array<string | Uint8Array> = [];
  closed = false;
  onopen: (() => void) | null = null;
  onerror: (() => void) | null = null;
  onclose: ((event: {reason: string}) => void) | null = null;
  onmessage: ((event: {data: unknown}) => void) | null = null;

  constructor(readonly url: string) {
    FakeSocket.last = this;
    FakeSocket.onSend = () => {};
    setTimeout(() => this.onopen?.(), 0);
  }
  send(data: string | Uint8Array): void {
    this.sent.push(data);
    FakeSocket.onSend(this, data);
  }
  close(): void {
    this.closed = true;
  }
}

/** One file of an OPFS, in the folders `temp/1`. */
class FakeStorage {
  bytes: number[] = [];
  path = '';
  closed = false;
  room = Infinity;

  async getDirectory() {
    return this.folder('');
  }
  private folder(path: string): object {
    return {
      getDirectoryHandle: async (name: string) => this.folder(`${path}/${name}`),
      getFileHandle: async (name: string) => {
        this.path = `${path}/${name}`;
        return {createSyncAccessHandle: async () => this.handle()};
      },
    };
  }
  private handle() {
    return {
      truncate: (size: number) => {
        this.bytes.length = size;
      },
      // At most 3 bytes at once, as a write may take a part only.
      write: (bytes: Uint8Array, {at}: {at: number}) => {
        const part = bytes.subarray(0, Math.min(3, this.room - at));
        part.forEach((byte, index) => (this.bytes[at + index] = byte));
        return part.length;
      },
      flush: () => {},
      close: () => {
        this.closed = true;
      },
    };
  }
}

interface Options {
  Socket?: unknown;
  fetch?: unknown;
  storage?: FakeStorage;
}

/** Starts the script as the page does. */
function start(args: string[], options: Options = {}) {
  const out: Uint8Array[] = [];
  const errors: string[] = [];
  let text = '';
  const self = {
    location: {origin: 'https://site.test'},
    onmessage: null as ((event: {data: unknown}) => void) | null,
    close: vi.fn(),
  };
  const post = (data: string | ArrayBuffer) => {
    if (typeof data === 'string') text += data;
    else out.push(new Uint8Array(data));
  };
  const run = new Function(
    'self', 'postMessage', 'WebSocket', 'fetch', 'navigator', 'console', SCRIPT);
  run(
    self, post, options.Socket ?? FakeSocket, options.fetch,
    {storage: options.storage},
    {error: (line: string) => errors.push(line)},
  );
  self.onmessage!({data: {args, assets: {}}});
  return {
    out,
    errors,
    lines: () => text.split('\n').slice(0, -1),
    write: (bytes: number[]) =>
      self.onmessage!({data: new Uint8Array(bytes).buffer}),
    endInput: () => self.onmessage!({data: null}),
    isOpen: () => vi.waitFor(() => expect(FakeSocket.last.onmessage).not.toBeNull()),
    ended: () => vi.waitFor(() => expect(self.close).toHaveBeenCalledOnce(), 5000),
  };
}

/** The server answers each question with the next of these. */
function answers(...list: object[]): void {
  FakeSocket.onSend = (socket) =>
    socket.onmessage?.({data: JSON.stringify(list.shift())});
}

describe('the Worker of remote-logs', () => {
  it('gives the names, from the site of the page', async () => {
    const worker = start(['names', '', 't1']);
    answers({names: ['t1/a', 't1/b']});
    await worker.ended();
    expect(FakeSocket.last.url).toBe('wss://site.test/remote');
    expect(FakeSocket.last.sent).toEqual(['{"ticket":"t1"}']);
    expect(FakeSocket.last.closed).toBe(true);
    expect(worker.lines()).toEqual(['name t1/a', 'name t1/b']);
  });

  it('gives a full link, of a server of the option', async () => {
    const worker = start(['link', 'http://logs.test:81', 't1']);
    answers({names: ['t1/a']}, {url: '/remote/save/x'});
    await worker.ended();
    expect(FakeSocket.last.url).toBe('ws://logs.test:81/remote');
    expect(FakeSocket.last.sent[1]).toBe('{"save":["t1/a"]}');
    expect(worker.lines()).toEqual(['link http://logs.test:81/remote/save/x']);
  });

  it('asks for the wanted logs only', async () => {
    const worker = start(['link', '', 't1', 't1/b']);
    answers({names: ['t1/a', 't1/b']}, {url: '/remote/save/x'});
    await worker.ended();
    expect(FakeSocket.last.sent[1]).toBe('{"save":["t1/b"]}');
  });

  it('gives the error of the server, and a lost connection', async () => {
    const refused = start(['names', '', 't1']);
    answers({error: 'no ticket t1'});
    await refused.ended();
    expect(refused.lines()).toEqual(['error no ticket t1']);

    const lost = start(['names', '', 't1']);
    FakeSocket.onSend = (socket) => socket.onclose?.({reason: ''});
    await lost.ended();
    expect(lost.lines()).toEqual(['error the server closed the connection']);
  });

  it('writes a download to the file, part by part', async () => {
    const storage = new FakeStorage();
    const fetched: string[] = [];
    const fetch = async (url: string) => {
      fetched.push(url);
      const body = new ReadableStream<Uint8Array>({
        start(controller) {
          controller.enqueue(new Uint8Array([1, 2, 3, 4, 5]));
          controller.enqueue(new Uint8Array([6, 7]));
          controller.close();
        },
      });
      return new Response(body, {headers: {'Content-Length': '7'}});
    };
    const worker = start(
      ['download', '', 't1', 'temp/1/log.txt'], {fetch, storage});
    answers({names: ['t1/a']}, {url: '/remote/save/x'});
    await worker.ended();
    expect(fetched).toEqual(['https://site.test/remote/save/x']);
    expect(storage.path).toBe('/temp/1/log.txt');
    expect(storage.bytes).toEqual([1, 2, 3, 4, 5, 6, 7]);
    expect(storage.closed).toBe(true);
    expect(worker.lines()).toEqual(['share 0.714', 'saved']);
  });

  it('closes the file when a download fails', async () => {
    const storage = new FakeStorage();
    storage.room = 2;
    const full = start(['download', '', 't1', 'temp/1/log.txt'],
      {fetch: async () => new Response(new Uint8Array([1, 2, 3])), storage});
    answers({names: ['t1/a']}, {url: '/x'});
    await full.ended();
    expect(full.lines()).toEqual(['error no space for the log']);
    expect(storage.closed).toBe(true);

    const gone = start(['download', '', 't1', 'temp/1/log.txt'],
      {fetch: async () => new Response('', {status: 404}), storage});
    answers({names: ['t1/a']}, {url: '/x'});
    await gone.ended();
    expect(gone.lines()).toEqual(['error the server answered 404']);
  });

  it('carries messages both ways, also those before the open', async () => {
    const worker = start(['engine', '']);
    // Two messages, in parts that do not fit them.
    worker.write([2, 0, 0, 0, 7]);
    await worker.isOpen();
    worker.write([8, 1, 0, 0]);
    worker.write([0, 9]);
    expect(FakeSocket.last.sent).toEqual(
      [new Uint8Array([7, 8]), new Uint8Array([9])]);

    FakeSocket.last.onmessage!({data: new Uint8Array([5, 6, 7]).buffer});
    FakeSocket.last.onmessage!({data: '{"a text": "of the host"}'});
    expect(worker.out).toEqual([new Uint8Array([3, 0, 0, 0, 5, 6, 7])]);

    worker.endInput();
    await worker.ended();
    expect(FakeSocket.last.closed).toBe(true);
    expect(worker.errors).toEqual([]);
  });

  it('ends the engine with the reason of the loss', async () => {
    const worker = start(['engine', '']);
    await worker.isOpen();
    FakeSocket.last.onclose!({reason: 'the engine ended'});
    await worker.ended();
    expect(worker.errors).toEqual(['the engine ended']);
    expect(worker.lines()).toEqual([]);

    const unreachable = start(['engine', '']);
    FakeSocket.last.onopen = null;
    FakeSocket.last.onerror!();
    await unreachable.ended();
    expect(unreachable.errors).toEqual(['the server cannot be reached']);
  });
});

const REMOTE_URL = process.env.IV_REMOTE_URL;

describe.skipIf(!REMOTE_URL)('the Worker against the example host', () => {
  it('gives names, and downloads them', async () => {
    const ticket = process.env.IV_REMOTE_TICKET ?? 'android-logs';
    const names = start(['names', REMOTE_URL!, ticket], {Socket: WebSocket});
    await names.ended();
    expect(names.lines()[0]).toMatch(/^name /);

    const storage = new FakeStorage();
    const download = start(['download', REMOTE_URL!, ticket, 'a/log.txt'],
      {Socket: WebSocket, fetch, storage});
    await download.ended();
    expect(download.lines().at(-1)).toBe('saved');
    expect(storage.bytes.length).toBeGreaterThan(0);
  }, 30_000);
});
