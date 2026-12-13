import assert from 'node:assert/strict';
import test from 'node:test';

import {conditions, count, levelsOf, size} from '../webview/core/Words.js';

test('counts have commas between thousands', () => {
  assert.equal(count(0), '0');
  assert.equal(count(999), '999');
  assert.equal(count(1284512n), '1,284,512');
});

test('sizes have one decimal below 10, as the desktop app', () => {
  assert.equal(size(512), '512 B');
  assert.equal(size(1500), '1.5 KB');
  assert.equal(size(12_000_000n), '12 MB');
  assert.equal(size(2_500_000_000), '2.5 GB');
});

const match = (pattern: string) =>
    ({pattern: () => pattern, ignoreCase: () => true});

test('a predicate in words', () => {
  assert.equal(conditions(null), '');
  assert.equal(
      conditions({
        levels: () => (1 << 4) | (1 << 5),
        pid: () => null,
        tid: () => null,
        tag: () => match('SyncWorker'),
        message: () => match('retry'),
      }),
      'levels: W E, tag: SyncWorker, message: retry');
  assert.deepEqual(levelsOf(0), []);
});
