import assert from 'node:assert/strict';
import test from 'node:test';

import {baseName, titleOf} from '../src/core/Labels.js';

test('a name is the last part of a path of either kind', () => {
  assert.equal(baseName('/logs/a.log'), 'a.log');
  assert.equal(baseName('C:\\logs\\b.log'), 'b.log');
  assert.equal(baseName('/logs/'), 'logs');
});

test('a tab is named by its files, or its device', () => {
  assert.equal(titleOf({kind: 'files', paths: ['/l/a.log']}), 'a.log');
  assert.equal(
      titleOf({kind: 'files', paths: ['/l/a.log', '/l/b.log', '/l/c.log']}),
      'a.log +2');
  assert.equal(titleOf({kind: 'empty'}), 'Log Viewer');
  assert.equal(titleOf({kind: 'stream'}), 'Device');
  assert.equal(
      titleOf({kind: 'stream'}, {
        files: [],
        phase: 'loading',
        lines: 0,
        stream: {serial: 'emulator-5554', file: '/c/x.log', running: true},
      }),
      'emulator-5554');
});

test('what the page says comes before what the tab was opened on', () => {
  assert.equal(
      titleOf(
          {kind: 'files', paths: ['/l/a.log']},
          {files: ['/l/b.log'], phase: 'loaded', lines: 3}),
      'b.log');
});
