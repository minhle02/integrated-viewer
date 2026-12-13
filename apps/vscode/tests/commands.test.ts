import assert from 'node:assert/strict';
import test from 'node:test';

import {view} from 'ivlogcat/web';

import {intentsOf} from '../webview/core/Commands.js';

test('a command becomes the intents of view.fbs', () => {
  const [open] = intentsOf({kind: 'openPaths', paths: ['/a'], arrange: true});
  assert.ok(open instanceof view.OpenPathsT);
  assert.deepEqual([open.paths, open.arrange], [['/a'], true]);
  assert.ok(intentsOf({kind: 'closeFiles'})[0] instanceof view.FilesCloseT);
  const [mark] = intentsOf({kind: 'bookmarkRow', panel: 1, row: 7});
  assert.ok(mark instanceof view.BookmarkRowT);
  assert.equal(mark.row, 7n);
});

test('what only the page does has no intent here', () => {
  assert.deepEqual(intentsOf({kind: 'focusSearch'}), []);
  assert.deepEqual(intentsOf({kind: 'copy'}), []);
  assert.equal(intentsOf({kind: 'copy', panel: 0}).length, 1);
});
