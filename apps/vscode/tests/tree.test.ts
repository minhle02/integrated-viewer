import assert from 'node:assert/strict';
import test from 'node:test';

import {folderFiles} from '../src/core/FolderFiles.js';
import {fileNodes, tabNode, without} from '../src/core/TreeModel.js';

const files = ['/l/a.log', '/l/b.log', '/l/c.log'];

test('a tab of files, and its files under it', () => {
  const entry = {
    id: 3,
    title: 'a.log +2',
    source: {kind: 'files' as const, paths: files},
    latest: {files, phase: 'loaded' as const, lines: 10},
    files,
  };
  assert.deepEqual(tabNode(entry), {
    kind: 'tab',
    id: 3,
    label: 'a.log +2',
    description: '3 files',
    stream: false,
    recording: false,
  });
  assert.deepEqual(fileNodes(entry).map((node) => node.label),
                   ['a.log', 'b.log', 'c.log']);
  assert.deepEqual(fileNodes(entry)[1],
                   {kind: 'file', tabId: 3, index: 1, label: 'b.log',
                    path: '/l/b.log', capture: false});
});

test('a tab of a stream says whether it records', () => {
  const capture = '/c/capture.log';
  const node = (running: boolean) => tabNode({
    id: 1,
    title: 'emulator-5554',
    source: {kind: 'stream'},
    latest: {
      files: [],
      phase: 'loading',
      lines: 0,
      stream: {serial: 'emulator-5554', file: capture, running},
    },
    files: [capture],
  });
  assert.equal(node(true).description, 'recording');
  assert.equal(node(false).recording, false);
  const none = tabNode({
    id: 2,
    title: 'Device',
    source: {kind: 'stream'},
    latest: undefined,
    files: [],
  });
  assert.equal(none.description, 'no device yet');
});

test('a file taken out leaves the others in order', () => {
  assert.deepEqual(without(files, 1), ['/l/a.log', '/l/c.log']);
  assert.deepEqual(without(['/l/a.log'], 0), []);
});

test('a folder gives its own files, not hidden ones, by name', () => {
  assert.deepEqual(
      folderFiles('/logs', [
        {name: 'b.log', file: true},
        {name: 'sub', file: false},
        {name: '.DS_Store', file: true},
        {name: 'a.log', file: true},
      ]),
      ['/logs/a.log', '/logs/b.log']);
  assert.deepEqual(folderFiles('C:\\logs\\', [{name: 'a.log', file: true}]),
                   ['C:\\logs\\a.log']);
});
