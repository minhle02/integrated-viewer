import {describe, expect, it} from 'vitest';
import type {IvMirrorEvents} from '../IvMirrorHost';
import {
  MIRROR_CHANNEL_ID,
  MOVES_HIGH_WATER_BYTES,
  MirrorHost,
} from './MirrorHost';
import {FakePeerConnection, type FakeDataChannel} from './testing/FakeRtc';

const REQUEST = {serial: 'S', displayId: 3};
const MOVE = {
  type: 'touch',
  action: 'move',
  pointerId: -2,
  x: 1,
  y: 2,
  videoWidth: 10,
  videoHeight: 20,
} as const;

function recorder(): {events: IvMirrorEvents; log: unknown[][]} {
  const log: unknown[][] = [];
  const note =
    (name: string) =>
    (...args: unknown[]): void =>
      void log.push([name, ...args]);
  return {
    log,
    events: {
      started: note('started'),
      sized: note('sized'),
      track: note('track'),
      packet: note('packet'),
      link: note('link'),
      stopped: note('stopped'),
    },
  };
}

/** A host with a WebRTC connection, whose backend is the test. */
function connected(): {
  host: MirrorHost;
  pc: FakePeerConnection;
  channel: FakeDataChannel;
  lose: () => void;
  sent: () => Array<Record<string, unknown>>;
  answer: (message: object) => void;
} {
  const host = new MirrorHost(async () => undefined);
  const pc = new FakePeerConnection({iceServers: []});
  const lose = host.attach(pc);
  const channel = pc.channels[0];
  channel.open();
  return {
    host,
    pc,
    channel,
    lose,
    sent: () => channel.sentTexts.map((text) => JSON.parse(text)),
    answer: (message) => channel.deliverRaw(JSON.stringify(message)),
  };
}

const settled = (): Promise<void> =>
  new Promise((resolve) => setTimeout(resolve, 0));

describe('MirrorHost', () => {
  it('offers two tracks and a channel of its own before the offer', () => {
    const {pc, channel} = connected();
    expect(pc.receivers).toHaveLength(2);
    expect(pc.receivers[0].jitterBufferTarget).toBe(0);
    expect(channel.init).toEqual({
      ordered: true,
      negotiated: true,
      id: MIRROR_CHANNEL_ID,
    });
  });

  it('joins a mirror, and passes on its news and its input', async () => {
    const {host, sent, answer} = connected();
    const {events, log} = recorder();
    const mirror = host.open(REQUEST, events);
    expect(log).toEqual([]);
    await settled();
    expect(sent()).toEqual([{type: 'open', id: 1, track: 0, ...REQUEST}]);

    answer({type: 'started', id: 1, deviceName: 'T', width: 10, height: 20});
    answer({type: 'sized', id: 1, width: 20, height: 10});
    answer({type: 'sized', id: 99, width: 1, height: 1});
    mirror.send(MOVE);
    expect(log).toEqual([
      ['started', {deviceName: 'T', width: 10, height: 20}],
      ['track', {id: 'track 0'}],
      ['sized', {width: 20, height: 10}],
    ]);
    expect(sent()[1]).toEqual({type: 'input', id: 1, input: MOVE});

    answer({type: 'stopped', id: 1, reason: 'gone'});
    mirror.send(MOVE);
    mirror.close();
    expect(log.at(-1)).toEqual(['stopped', 'gone']);
    expect(sent()).toHaveLength(2);
  });

  it('gives each mirror its own track, and a closed one frees its track', async () => {
    const {host, sent} = connected();
    const first = host.open(REQUEST, recorder().events);
    host.open(REQUEST, recorder().events);
    const third = recorder();
    host.open(REQUEST, third.events);
    await settled();
    expect(sent().map((message) => message.track)).toEqual([0, 1]);
    expect(third.log[0][0]).toBe('stopped');

    first.close();
    host.open(REQUEST, recorder().events);
    await settled();
    expect(sent().slice(2)).toEqual([
      {type: 'close', id: 1},
      {type: 'open', id: 3, track: 0, ...REQUEST},
    ]);
  });

  it('never joins a mirror that was closed before the connection was there', async () => {
    const {host, sent} = connected();
    const {events, log} = recorder();
    host.open(REQUEST, events).close();
    await settled();
    expect(sent()).toEqual([]);
    expect(log).toEqual([]);
  });

  it('leaves moves out while the channel is full, and nothing else', async () => {
    const {host, channel, sent} = connected();
    const mirror = host.open(REQUEST, recorder().events);
    await settled();
    channel.setBufferedAmount(MOVES_HIGH_WATER_BYTES + 1);
    mirror.send(MOVE);
    mirror.send({...MOVE, action: 'up'});
    expect(sent().slice(1)).toMatchObject([{input: {action: 'up'}}]);
  });

  it('ends everything when the connection is lost', async () => {
    const {host, lose} = connected();
    const {events, log} = recorder();
    host.open(REQUEST, events);
    const displays = host.displays('S', {signal: new AbortController().signal});
    await settled();
    lose();
    lose();
    expect(log).toEqual([['stopped', expect.stringContaining('lost')]]);
    await expect(displays).rejects.toThrow('lost');
  });

  it('says that it needs WebRTC when the session has only a WebSocket', async () => {
    const host = new MirrorHost(async () => undefined);
    const {events, log} = recorder();
    host.open(REQUEST, events);
    await settled();
    expect(log).toEqual([['stopped', expect.stringContaining('WebRTC')]]);
  });

  it('gives the reason when there is no connection at all', async () => {
    const host = new MirrorHost(async () => {
      throw new Error('no backend');
    });
    const {events, log} = recorder();
    host.open(REQUEST, events);
    await settled();
    expect(log).toEqual([['stopped', 'no backend']]);
  });

  it('lists the displays, or gives the reason', async () => {
    const {host, sent, answer} = connected();
    const {signal} = new AbortController();
    const good = host.displays('S', {signal});
    const bad = host.displays('T', {signal});
    await settled();
    expect(sent()).toEqual([
      {type: 'displays', id: 1, serial: 'S'},
      {type: 'displays', id: 2, serial: 'T'},
    ]);
    answer({type: 'failed', id: 2, reason: 'no such device'});
    answer({type: 'displays', id: 1, displays: [{id: 0, width: 1, height: 2}]});
    await expect(good).resolves.toEqual([{id: 0, width: 1, height: 2}]);
    await expect(bad).rejects.toThrow('no such device');
  });

  it('stops waiting for the displays when it is aborted', async () => {
    const {host, answer} = connected();
    const abort = new AbortController();
    const displays = host.displays('S', {signal: abort.signal});
    await settled();
    abort.abort(new Error('too late'));
    await expect(displays).rejects.toThrow('too late');
    answer({type: 'displays', id: 1, displays: []});
  });
});
