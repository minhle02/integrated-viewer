import assert from 'node:assert/strict';
import test from 'node:test';

import {emptyLine, moved, parts, shiftLeft} from '../webview/core/Suggestions.js';

test('a value is cut into marked and plain parts', () => {
  assert.deepEqual(parts('ActMgr', [0, 1, 2]), [
    {text: 'Act', marked: true},
    {text: 'Mgr', marked: false},
  ]);
  assert.deepEqual(parts('abc', []), [{text: 'abc', marked: false}]);
  assert.deepEqual(parts('', []), []);
  assert.deepEqual(parts('abc', [0, 2]), [
    {text: 'a', marked: true},
    {text: 'b', marked: false},
    {text: 'c', marked: true},
  ]);
});

test('marks are byte offsets, and a wide character is marked as a whole', () => {
  // "é" takes 2 bytes, so "b" is at byte 2 and "c" at byte 3.
  assert.deepEqual(parts('éxbc', [0]), [
    {text: 'é', marked: true},
    {text: 'xbc', marked: false},
  ]);
  assert.deepEqual(parts('éxbc', [3]), [
    {text: 'éx', marked: false},
    {text: 'b', marked: true},
    {text: 'c', marked: false},
  ]);
  assert.deepEqual(parts('é', [1]), [{text: 'é', marked: true}]);
});

test('Down and Up choose a row, and no row is chosen at first', () => {
  assert.equal(moved(null, 3, 'ArrowDown'), 0);
  assert.equal(moved(0, 3, 'ArrowDown'), 1);
  assert.equal(moved(2, 3, 'ArrowDown'), 2);
  assert.equal(moved(2, 3, 'ArrowUp'), 1);
  assert.equal(moved(0, 3, 'ArrowUp'), null);
  assert.equal(moved(null, 3, 'ArrowUp'), null);
  assert.equal(moved(null, 0, 'ArrowDown'), null);
  assert.equal(moved(5, 3, 'a'), null);
  assert.equal(moved(1, 3, 'a'), 1);
});

test('the empty drop-down says what to do', () => {
  assert.equal(emptyLine(''), 'No recent values');
  assert.equal(emptyLine('x'), 'Enter or click outside to keep this value');
});

test('a drop-down past the window edge moves left', () => {
  assert.equal(shiftLeft(500, 800), 0);
  assert.equal(shiftLeft(850, 800), 50);
});
