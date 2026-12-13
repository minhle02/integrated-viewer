import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import {decodeLogRecord, encodeFrame, FrameKind, FrameReader, MAX_FRAME_BYTES} from '../src/node/index.js';

import {REPOSITORY} from './support.js';

/** The golden frames: what the C++ codec wrote. */
function golden(): Map<string, Uint8Array> {
  const lines = new Map<string, Uint8Array>();
  const file = path.join(REPOSITORY, 'tests/data/host/frames.hex');
  for (const line of readFileSync(file, 'utf8').split(/\r?\n/)) {
    const split = line.indexOf(': ');
    if (!line.startsWith('#') && split > 0) {
      lines.set(
          line.slice(0, split),
          new Uint8Array(Buffer.from(line.slice(split + 2), 'hex')));
    }
  }
  return lines;
}

test('each golden line is one frame, and is written the same', () => {
  const lines = golden();
  assert.ok(lines.size >= 14);
  for (const [label, bytes] of lines) {
    const reader = new FrameReader();
    reader.feed(bytes);
    const frame = reader.next();
    assert.ok(frame, label);
    assert.equal(reader.next(), undefined, label);
    assert.equal(reader.midFrame(), false, label);
    assert.deepEqual(encodeFrame(frame.kind, frame.payload), bytes, label);
  }
});

test('frames are found in pieces of any size', () => {
  const all = Buffer.concat([...golden().values()]);
  for (const size of [1, 3, 7, 64, all.length]) {
    const reader = new FrameReader();
    let found = 0;
    for (let at = 0; at < all.length; at += size) {
      reader.feed(all.subarray(at, at + size));
      while (reader.next() !== undefined) {
        ++found;
      }
    }
    assert.equal(found, golden().size, `pieces of ${size}`);
    assert.equal(reader.midFrame(), false);
  }
});

test('a length no frame has is refused', () => {
  const reader = new FrameReader();
  const header = new Uint8Array(5);
  new DataView(header.buffer).setUint32(0, MAX_FRAME_BYTES + 1, true);
  reader.feed(header);
  assert.throws(() => reader.next(), RangeError);
  assert.throws(() => reader.next(), RangeError);
});

test('a log record of the program is read', () => {
  const reader = new FrameReader();
  reader.feed(golden().get('log')!);
  const frame = reader.next()!;
  assert.equal(frame.kind, FrameKind.LogMessage);
  const record = decodeLogRecord(frame.payload);
  assert.ok(record);
  assert.ok(record.text.length > 0);
  assert.equal(decodeLogRecord(new Uint8Array(8)), undefined);
});
