import assert from 'node:assert/strict';
import test from 'node:test';

import {OpenTimes} from '../src/core/OpenTimes.js';
import type {TabSummary} from '../src/core/Protocol.js';

const summary = (phase: TabSummary['phase'], lines: number): TabSummary =>
    ({files: ['/a'], phase, lines});

test('first rows, then loaded, each said once', () => {
  const times = new OpenTimes(100);
  assert.equal(times.seen(summary('loading', 0), 150), undefined);
  assert.equal(
      times.seen(summary('loading', 20), 180),
      'opened: first rows after 80 ms');
  assert.equal(times.seen(summary('loading', 40), 190), undefined);
  assert.equal(
      times.seen(summary('loaded', 900), 400.4),
      'opened: 900 lines loaded after 300 ms');
  assert.equal(times.seen(summary('loaded', 900), 500), undefined);
});

test('a file loaded at once says both in one line', () => {
  const times = new OpenTimes(0);
  assert.equal(
      times.seen(summary('loaded', 5), 42),
      'opened: first rows and 5 lines loaded after 42 ms');
  assert.equal(times.seen(summary('loaded', 5), 50), undefined);
});
