import {describe, expect, it} from 'vitest';
import {createRemote, remoteUrl, ticketOf, type RemoteSocket} from './remote';

/** A socket the test drives: it records what is sent, and fires events. */
class FakeSocket implements RemoteSocket {
  binaryType = 'blob';
  readyState = 0;
  sent: Array<string | Uint8Array> = [];
  private listeners = new Map<string, Array<(event: {data: unknown}) => void>>();

  send(data: string | Uint8Array): void {
    this.sent.push(data);
  }

  addEventListener(type: string, listener: (event: {data: unknown}) => void): void {
    this.listeners.set(type, [...(this.listeners.get(type) ?? []), listener]);
  }

  fire(type: string, data?: unknown): void {
    if (type === 'open') this.readyState = 1;
    if (type === 'close') this.readyState = 3;
    for (const listener of this.listeners.get(type) ?? []) listener({data});
  }
}

describe('remoteUrl and ticketOf', () => {
  it('reaches the host on the page origin, and reads the ticket', () => {
    expect(remoteUrl('https://example.test:8443/viewer/?ticket=t1')).toBe(
      'wss://example.test:8443/remote',
    );
    expect(remoteUrl('http://localhost:8080/')).toBe('ws://localhost:8080/remote');
    expect(ticketOf('https://x.test/?ticket=android-logs')).toBe('android-logs');
    expect(ticketOf('https://x.test/')).toBeNull();
    expect(ticketOf('https://x.test/?ticket=')).toBeNull();
  });
});

describe('createRemote', () => {
  it('sends what waited for the socket, in order, once it opens', () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    remote.send(new Uint8Array([1]));
    remote.send(new Uint8Array([2]));
    expect(socket.sent).toEqual([]);
    socket.fire('open');
    remote.send(new Uint8Array([3]));
    expect(socket.sent).toEqual([
      new Uint8Array([1]),
      new Uint8Array([2]),
      new Uint8Array([3]),
    ]);
    expect(socket.binaryType).toBe('arraybuffer');
  });

  it('gives the engine its messages, and the names to chooseFiles', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    const received: Uint8Array[] = [];
    remote.onReceive((message) => received.push(message));
    socket.fire('open');

    const names = remote.chooseFiles();
    expect(socket.sent).toEqual([JSON.stringify({ticket: 't1'})]);
    socket.fire('message', new Uint8Array([7, 8]).buffer);
    socket.fire('message', JSON.stringify({names: ['t1/log01', 't1/log02']}));

    await expect(names).resolves.toEqual(['t1/log01', 't1/log02']);
    expect(received).toEqual([new Uint8Array([7, 8])]);
  });

  it('rejects chooseFiles with the error the host gives', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    socket.fire('open');
    const names = remote.chooseFiles();
    socket.fire('message', JSON.stringify({error: 'no ticket t1'}));
    await expect(names).rejects.toThrow('no ticket t1');
  });

  it('tells of a lost connection once, also to a handler set after', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    socket.fire('open');
    const waiting = remote.chooseFiles();
    socket.fire('error');
    socket.fire('close');
    await expect(waiting).rejects.toThrow('cannot be reached');

    const told: string[] = [];
    remote.onClose((why) => told.push(why));
    expect(told).toEqual(['the host cannot be reached']);
    remote.send(new Uint8Array([1]));
    expect(socket.sent).toEqual([JSON.stringify({ticket: 't1'})]);
    await expect(remote.chooseFiles()).rejects.toThrow('cannot be reached');
  });

  it('lists a folder of the host, in the order asked', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    socket.fire('open');
    expect(remote.rootFolder).toBe('t1');

    const first = remote.list!('t1');
    const second = remote.list!('t1/sub');
    expect(socket.sent).toEqual([
      JSON.stringify({list: 't1'}),
      JSON.stringify({list: 't1/sub'}),
    ]);
    socket.fire('message', JSON.stringify({entries: [{name: 't1/a', folder: false, size: 5}]}));
    socket.fire('message', JSON.stringify({error: 'no folder t1/sub'}));

    await expect(first).resolves.toEqual([{name: 't1/a', folder: false, size: 5}]);
    await expect(second).rejects.toThrow('no folder t1/sub');
  });

  it('rejects a list that is not one', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    socket.fire('open');
    const entries = remote.list!('t1');
    socket.fire('message', JSON.stringify({names: []}));
    await expect(entries).rejects.toThrow('no list');
  });

  it('starts the download the host gives, once it answers', async () => {
    const socket = new FakeSocket();
    const downloads: Array<[string, string]> = [];
    const remote = createRemote('t1', socket, (url, name) => downloads.push([url, name]));
    socket.fire('open');

    const saved = remote.save!(['t1/a', 't1/b'], 'combined.log');
    expect(socket.sent).toEqual([JSON.stringify({save: ['t1/a', 't1/b']})]);
    expect(downloads).toEqual([]);
    socket.fire('message', JSON.stringify({url: '/remote/save/abc'}));

    await expect(saved).resolves.toBeUndefined();
    expect(downloads).toEqual([['/remote/save/abc', 'combined.log']]);
  });

  it('does not download when the host refuses or gives no link', async () => {
    const socket = new FakeSocket();
    const downloads: string[] = [];
    const remote = createRemote('t1', socket, (url) => downloads.push(url));
    socket.fire('open');

    const refused = remote.save!(['t2/a'], 'a.log');
    socket.fire('message', JSON.stringify({error: 'not of this ticket'}));
    await expect(refused).rejects.toThrow('not of this ticket');

    const empty = remote.save!(['t1/a'], 'a.log');
    socket.fire('message', JSON.stringify({}));
    await expect(empty).rejects.toThrow('no download');
    expect(downloads).toEqual([]);
  });

  it('rejects list and save after a lost connection', async () => {
    const socket = new FakeSocket();
    const remote = createRemote('t1', socket);
    socket.fire('open');
    const waiting = remote.save!(['t1/a'], 'a.log');
    socket.fire('close');
    await expect(waiting).rejects.toThrow('closed');
    await expect(remote.list!('t1')).rejects.toThrow('closed');
    await expect(remote.save!(['t1/a'], 'a.log')).rejects.toThrow('closed');
  });
});
