import assert from 'node:assert/strict';
import test from 'node:test';

import {dragRows, outside} from '../webview/core/DragScroll.js';

test('how far out of the rows a point is', () => {
  assert.equal(outside(50, 10, 100), 0);
  assert.equal(outside(4, 10, 100), -6);
  assert.equal(outside(130, 10, 100), 30);
});

test('dragging out scrolls toward the pointer, faster farther out', () => {
  assert.equal(dragRows(0, 0.016, 40), 0);
  // 10 + 2 x 5 = 20 rows a second, for a tenth of a second.
  assert.equal(dragRows(5, 0.1, 40), 2);
  assert.equal(dragRows(-5, 0.1, 40), -2);
  // A long frame counts as a tenth of a second.
  assert.equal(dragRows(5, 3, 40), 2);
  // Never more than a screen less one row.
  assert.equal(dragRows(2000, 0.1, 40), 39);
  assert.equal(dragRows(2000, 0.1, 1), 1);
});
