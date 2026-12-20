import assert from 'node:assert/strict';
import test from 'node:test';

import type {Ask, TabSummary, ToView} from '../src/core/Protocol.js';
import {type TabHost, TabRelay} from '../src/core/TabRelay.js';

class FakeHost implements TabHost {
  readonly posted: ToView[] = [];
  readonly sent: {kind: number; bytes: Uint8Array}[] = [];
  readonly summaries: TabSummary[] = [];
  clipboard = '';
  answers = new Map<string, () => Promise<unknown>>();

  post(message: ToView): void {
    this.posted.push(message);
  }
  toProgram(kind: number, bytes: Uint8Array): void {
    this.sent.push({kind, bytes});
  }
  answer(ask: Ask): Promise<unknown> {
    return this.answers.get(ask.kind)?.() ?? Promise.reject(new Error('no'));
  }
  setClipboard(text: string): void {
    this.clipboard = text;
  }
  summary(summary: TabSummary): void {
    this.summaries.push(summary);
  }
  timings(): void {}
  setting(): void {}
}

const settle = () => new Promise((resolve) => setImmediate(resolve));

test('what comes before the page is ready waits, in order', () => {
  const host = new FakeHost();
  const relay = new TabRelay(host, {kind: 'files', paths: ['/l/a.log']});
  relay.fromProgram(0, new Uint8Array([1]));
  relay.command({kind: 'focusSearch'});
  assert.equal(host.posted.length, 0);

  relay.fromView({type: 'ready'});
  assert.deepEqual(
      host.posted.map((m) => m.type), ['command', 'frame', 'command']);
  assert.deepEqual(host.posted[0], {
    type: 'command',
    command: {kind: 'openPaths', paths: ['/l/a.log'], arrange: false},
  });

  relay.fromProgram(0, new Uint8Array([2]));
  assert.equal(host.posted.length, 4);
});

test('a tab of a stream, or of nothing, asks nothing first', () => {
  for (const source of [{kind: 'stream'}, {kind: 'empty'}] as const) {
    const host = new FakeHost();
    new TabRelay(host, source).fromView({type: 'ready'});
    assert.deepEqual(host.posted, []);
  }
});

test('frames of the page go to the program', () => {
  const host = new FakeHost();
  const relay = new TabRelay(host, {kind: 'empty'});
  relay.fromView({type: 'frame', kind: 0, bytes: new Uint8Array([7])});
  assert.deepEqual(host.sent, [{kind: 0, bytes: new Uint8Array([7])}]);
});

test('a frame of the program owns its bytes', () => {
  const host = new FakeHost();
  const relay = new TabRelay(host, {kind: 'empty'});
  relay.fromView({type: 'ready'});
  const big = new Uint8Array(100);
  relay.fromProgram(0, big.subarray(10, 12));
  const posted = host.posted[0] as {bytes: Uint8Array};
  assert.equal(posted.bytes.buffer.byteLength, 2);
});

test('an ask is answered with its id, or with why not', async () => {
  const host = new FakeHost();
  host.answers.set('chooseFiles', async () => ['/l/b.log']);
  const relay = new TabRelay(host, {kind: 'empty'});
  relay.fromView({type: 'ready'});
  relay.fromView({type: 'ask', id: 4, ask: {kind: 'chooseFiles'}});
  relay.fromView(
      {type: 'ask', id: 5, ask: {kind: 'chooseSaveFile', suggestedName: 'x'}});
  await settle();
  assert.deepEqual(host.posted, [
    {type: 'answer', id: 4, value: ['/l/b.log']},
    {type: 'answer', id: 5, error: 'no'},
  ]);
});

test('a program that ends is told to the page once, and takes no more', () => {
  const host = new FakeHost();
  const relay = new TabRelay(host, {kind: 'empty'});
  relay.fromView({type: 'ready'});
  relay.programClosed('gone');
  relay.programClosed('gone again');
  relay.fromView({type: 'frame', kind: 0, bytes: new Uint8Array([1])});
  assert.deepEqual(host.posted, [{type: 'closed', why: 'gone'}]);
  assert.deepEqual(host.sent, []);
});

test('the clipboard and summaries go to the host', () => {
  const host = new FakeHost();
  const relay = new TabRelay(host, {kind: 'empty'});
  relay.fromView({type: 'clipboard', text: 'a line'});
  relay.fromView(
      {type: 'summary', summary: {files: [], phase: 'closed', lines: 0}});
  assert.equal(host.clipboard, 'a line');
  assert.equal(host.summaries.length, 1);
});
