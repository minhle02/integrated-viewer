import assert from 'node:assert/strict';
import test from 'node:test';

import {isSelected} from '../webview/core/Selected.js';

const selection = (runs: [bigint, bigint][]) => ({
  runsLength: () => runs.length,
  runs: (index: number) => {
    const run = runs[index];
    return run === undefined ? null :
                               {first: () => run[0], count: () => run[1]};
  },
});

test('a row is selected when a run has it', () => {
  const runs = selection([[2n, 3n], [8n, 1n], [20n, 5n]]);
  const selected = [...Array(30).keys()]
                       .map((row) => BigInt(row))
                       .filter((row) => isSelected(runs, row));
  assert.deepEqual(
      selected, [2n, 3n, 4n, 8n, 20n, 21n, 22n, 23n, 24n]);
});

test('nothing is selected without a selection or runs', () => {
  assert.equal(isSelected(null, 0n), false);
  assert.equal(isSelected(selection([]), 0n), false);
});
