import assert from 'node:assert/strict';
import test from 'node:test';

import {sameSummary, summaryOf} from '../webview/core/Summary.js';

const files = (open: string[], phase: number, lines: bigint|null) => ({
  openLength: () => open.length,
  open: (index: number) => open[index] ?? null,
  phase: () => phase,
  lineCount: () => lines,
});

const stream = (shown: boolean, active: boolean) => ({
  shown: () => shown,
  active: () => active,
  serial: () => 'emulator-5554',
  file: () => '/c/capture.log',
  lineCount: () => 42n,
});

test('files and their phase', () => {
  assert.deepEqual(summaryOf(files(['/a', '/b'], 2, 100n), undefined), {
    files: ['/a', '/b'],
    phase: 'loaded',
    lines: 100,
  });
  assert.deepEqual(
      summaryOf(undefined, undefined), {files: [], phase: 'closed', lines: 0});
  assert.equal(summaryOf(files([], 3, null), undefined).phase, 'failed');
});

test('a stream shown, or running, is the tab\'s', () => {
  const summary = summaryOf(files([], 1, null), stream(true, true));
  assert.deepEqual(summary.stream, {
    serial: 'emulator-5554',
    file: '/c/capture.log',
    running: true,
  });
  assert.equal(summary.lines, 42);
  assert.equal(summaryOf(files([], 0, null), stream(false, false)).stream,
               undefined);
});

test('summaries are compared by what they hold', () => {
  const a = summaryOf(files(['/a'], 2, 1n), undefined);
  assert.ok(sameSummary(a, summaryOf(files(['/a'], 2, 1n), undefined)));
  assert.ok(!sameSummary(a, summaryOf(files(['/a'], 2, 2n), undefined)));
  assert.ok(!sameSummary(undefined, a));
});
