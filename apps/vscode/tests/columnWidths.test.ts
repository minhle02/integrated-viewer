import assert from 'node:assert/strict';
import test from 'node:test';

import {
  dragged, NARROWEST_COLUMN, template,
} from '../webview/core/ColumnWidths.js';

test('a column follows the drag, but no narrower than the least', () => {
  assert.equal(dragged(80, 25.4), 105);
  assert.equal(dragged(80, -200), NARROWEST_COLUMN);
});

test('fixed columns in pixels, and the last takes the rest', () => {
  assert.equal(template([90, 160]), '90px 160px minmax(0, 1fr)');
});
