import assert from 'node:assert/strict';
import test from 'node:test';

import {textParts} from '../webview/core/CellText.js';

const bytes = (text: string) => new TextEncoder().encode(text);

test('text with no span is one part', () => {
  assert.deepEqual(
      textParts(bytes('sync failed'), []),
      [{text: 'sync failed', marked: false}]);
  assert.deepEqual(textParts(bytes(''), []), []);
});

test('spans are cut out, at the ends too', () => {
  assert.deepEqual(
      textParts(bytes('a timeout b'), [{offset: 2, length: 7}]), [
        {text: 'a ', marked: false},
        {text: 'timeout', marked: true},
        {text: ' b', marked: false},
      ]);
  assert.deepEqual(
      textParts(bytes('ab'), [{offset: 0, length: 1}, {offset: 1, length: 1}]),
      [{text: 'a', marked: true}, {text: 'b', marked: true}]);
});

test('spans count bytes, so UTF-8 is cut whole', () => {
  // "é" is two bytes, "한" three.
  assert.deepEqual(
      textParts(bytes('é한x'), [{offset: 2, length: 3}]), [
        {text: 'é', marked: false},
        {text: '한', marked: true},
        {text: 'x', marked: false},
      ]);
});

test('bytes that are not UTF-8 are shown, not dropped', () => {
  const parts = textParts(new Uint8Array([0x61, 0xff, 0x62]), []);
  assert.deepEqual(parts, [{text: 'a\uFFFDb', marked: false}]);
});

test('spans out of order or past the end are clipped', () => {
  assert.deepEqual(
      textParts(
          bytes('abcd'), [{offset: 2, length: 10}, {offset: 0, length: 1}]),
      [{text: 'ab', marked: false}, {text: 'cd', marked: true}]);
});
