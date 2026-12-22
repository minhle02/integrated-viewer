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

/** The labels of the items that come after the copy and the bookmark. */
const COPIES_OF_3 = [
  ['Copy 3 lines as: File name', false],
  ['Copy 3 lines as: Tag', false],
  ['Copy 3 lines as: Message', false],
  ['More fields', false],
  ['Copy 3 lines as filter: Tag', false],
  ['More filters', false],
];

test('one line: copy it, and bookmark it as the app allows', () => {
  const firstTwo = (choice: view.BookmarkChoice) =>
      labels(1n, choice).slice(0, 2);
  assert.deepEqual(firstTwo(view.BookmarkChoice.Add),
                   [['Copy 1 line', false], ['Bookmark line', false]]);
  assert.deepEqual(firstTwo(view.BookmarkChoice.Already),
                   [['Copy 1 line', false], ['Already bookmarked', true]]);
  assert.deepEqual(
      firstTwo(view.BookmarkChoice.Full),
      [['Copy 1 line', false], ['Bookmarks full (1,000 of 1,000)', true]]);
  assert.deepEqual(firstTwo(view.BookmarkChoice.NotLoaded),
                   [['Copy 1 line', false], ['Bookmark line', true]]);
  assert.equal(labels(1n, view.BookmarkChoice.Add)[2]?.[0],
               'Copy 1 line as: File name');
});

test('several lines: copies only, and no more than one copy takes', () => {
  assert.deepEqual(labels(3n), [['Copy 3 lines', false], ...COPIES_OF_3]);
  assert.deepEqual(labels(1234n)[0], ['Copy 1,234 lines', false]);
  assert.deepEqual(labels(20_000n)[0], ['Copy first 10,000 lines', false]);
  assert.deepEqual(
      labels(20_000n)[1], ['Copy first 10,000 lines as: File name', false]);
});

test('each copy says what it takes, and the less used are in sub-menus', () => {
  const items = rowMenuItems(menu(3n), 1000, '⌘C');
  const copies = items.map((item) => item.copy);
  assert.deepEqual(copies[0], {field: view.CopyField.Line, filter: false});
  assert.deepEqual(copies[2], {field: view.CopyField.Tag, filter: false});
  assert.deepEqual(copies[5], {field: view.CopyField.Tag, filter: true});
  const more = (at: number) =>
      (items[at]?.items ?? []).map((item) => [item.label, item.copy]);
  assert.equal(items[4]?.action, 'menu');
  assert.deepEqual(more(4), [
    ['Copy 3 lines as: Time', {field: view.CopyField.Time, filter: false}],
    ['Copy 3 lines as: PID', {field: view.CopyField.Pid, filter: false}],
    ['Copy 3 lines as: TID', {field: view.CopyField.Tid, filter: false}],
    ['Copy 3 lines as: Level', {field: view.CopyField.Level, filter: false}],
  ]);
  // No level: a filter chooses levels with buttons.
  assert.deepEqual(more(6), [
    ['Copy 3 lines as filter: Message',
     {field: view.CopyField.Message, filter: true}],
    ['Copy 3 lines as filter: PID', {field: view.CopyField.Pid, filter: true}],
    ['Copy 3 lines as filter: TID', {field: view.CopyField.Tid, filter: true}],
  ]);
  assert.deepEqual(items.map((item) => item.separated ?? false),
                   [false, true, false, false, false, true, false]);
});

test('nothing selected: no menu', () => {
  assert.deepEqual(rowMenuItems(null, 1000, '⌘C'), []);
  assert.deepEqual(labels(0n), []);
});
