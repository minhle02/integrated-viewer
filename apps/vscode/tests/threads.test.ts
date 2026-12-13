import assert from 'node:assert/strict';
import test from 'node:test';

import {threadsFor} from '../src/core/Threads.js';

test('auto takes the cores, from 2 to 6', () => {
  assert.equal(threadsFor('auto', 1), 2);
  assert.equal(threadsFor('auto', 4), 4);
  assert.equal(threadsFor('auto', 16), 6);
});

test('a number is taken, within what the program takes', () => {
  assert.equal(threadsFor(3, 16), 3);
  assert.equal(threadsFor(0, 16), 1);
  assert.equal(threadsFor(1000, 16), 256);
  assert.equal(threadsFor('8', 2), 8);
});

test('anything else is auto', () => {
  assert.equal(threadsFor(undefined, 4), 4);
  assert.equal(threadsFor('many', 4), 4);
  assert.equal(threadsFor(Number.NaN, 4), 4);
});
