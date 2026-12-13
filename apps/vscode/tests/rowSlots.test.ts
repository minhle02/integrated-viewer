import assert from 'node:assert/strict';
import test from 'node:test';

import {rowSlots} from '../webview/core/RowSlots.js';

function rows(count: number, top: number, first: number, held: number) {
  return {
    rowCount: () => BigInt(count),
    topRow: () => BigInt(top),
    firstHeld: () => BigInt(first),
    rowsLength: () => held,
  };
}

test('rows held fill the view in order', () => {
  assert.deepEqual(rowSlots(rows(100, 10, 5, 20), 3), [
    {index: 0, row: 10n, held: 5},
    {index: 1, row: 11n, held: 6},
    {index: 2, row: 12n, held: 7},
  ]);
});

test('rows not held are placeholders', () => {
  assert.deepEqual(rowSlots(rows(100, 10, 11, 1), 3).map((slot) => slot.held),
                   [undefined, 0, undefined]);
});

test('there are no slots past the last row', () => {
  assert.equal(rowSlots(rows(12, 10, 0, 12), 5).length, 2);
  assert.equal(rowSlots(rows(0, 0, 0, 0), 5).length, 0);
});
