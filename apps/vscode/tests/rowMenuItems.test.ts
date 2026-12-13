import assert from 'node:assert/strict';
import test from 'node:test';

import {view} from 'ivlogcat/web';

import {rowMenuItems} from '../webview/core/RowMenuItems.js';

const menu = (lines: bigint, bookmark: view.BookmarkChoice|null = null) => ({
  copyCount: () => lines,
  copyMost: () => 10_000n,
  bookmark: () => bookmark,
});

const labels = (lines: bigint, bookmark: view.BookmarkChoice|null = null) =>
    rowMenuItems(menu(lines, bookmark), 1000, '⌘C')
        .map((item) => [item.label, item.disabled ?? false]);

test('one line: copy it, and bookmark it as the app allows', () => {
  assert.deepEqual(labels(1n, view.BookmarkChoice.Add),
                   [['Copy 1 line', false], ['Bookmark line', false]]);
  assert.deepEqual(labels(1n, view.BookmarkChoice.Already),
                   [['Copy 1 line', false], ['Already bookmarked', true]]);
  assert.deepEqual(
      labels(1n, view.BookmarkChoice.Full),
      [['Copy 1 line', false], ['Bookmarks full (1,000 of 1,000)', true]]);
  assert.deepEqual(labels(1n, view.BookmarkChoice.NotLoaded),
                   [['Copy 1 line', false], ['Bookmark line', true]]);
});

test('several lines: copy only, and no more than one copy takes', () => {
  assert.deepEqual(labels(1234n), [['Copy 1,234 lines', false]]);
  assert.deepEqual(labels(20_000n), [['Copy first 10,000 lines', false]]);
});

test('nothing selected: no menu', () => {
  assert.deepEqual(rowMenuItems(null, 1000, '⌘C'), []);
  assert.deepEqual(labels(0n), []);
});
