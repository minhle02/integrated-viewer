import assert from 'node:assert/strict';
import test from 'node:test';

import * as flatbuffers from 'flatbuffers';
import {view} from 'ivlogcat/web';

import {searchEmpty, searchNote, statusItems} from '../webview/core/Status.js';

/** A section as the app sends it: packed, then read back. */
function section<T>(
    type: view.Section, made: NonNullable<view.StateT['section']>,
    reader: new () => T): T {
  const builder = new flatbuffers.Builder(256);
  builder.finish(new view.StateT(type, made).pack(builder));
  const state = view.State.getRootAsState(
      new flatbuffers.ByteBuffer(builder.asUint8Array()));
  return state.section(new reader()) as T;
}

const files = (made: view.FilesSectionT) =>
    section(view.Section.FilesSection, made, view.FilesSection);
const log = (rows: view.RowsViewT) => section(
    view.Section.LogSection, new view.LogSectionT(rows), view.LogSection);
const texts = (input: Parameters<typeof statusItems>[0]) =>
    statusItems(input).map((item) => item.text);

test('files: how many, lines, shown, the load and its problems', () => {
  const made = new view.FilesSectionT(
      ['/l/a.log', '/l/b.log'], false, [], view.FilesPhaseKind.Loading, null,
      null, null, 1284512n, 0.42, [new view.FileProblemT(1, 'denied')]);
  assert.deepEqual(
      texts({
        files: files(made),
        log: log(new view.RowsViewT(1000n, 0n, 0, true)),
        streams: false,
      }),
      [
        '2 files', '1,284,512 lines', '1,000 shown',
        '1 could not be read: denied', 'Loading, 42%',
        'Following the newest line',
      ]);
});

test('nothing open, and the devices there are', () => {
  const stream = section(
      view.Section.StreamSection,
      new view.StreamSectionT(
          true, [new view.DeviceT('a', view.DeviceStatus.Ready),
                 new view.DeviceT('b', view.DeviceStatus.Offline)]),
      view.StreamSection);
  assert.deepEqual(texts({stream, streams: true}),
                   ['No files open', '1 device ready']);
  assert.deepEqual(texts({stream, streams: false}), ['No files open']);
});

test('a stream whose view does not follow is paused', () => {
  const stream = section(
      view.Section.StreamSection,
      new view.StreamSectionT(
          true, [], null, 'emu', view.StreamPhaseKind.Running, null, null,
          'emu', '/c/x.log', 48310n, true, true),
      view.StreamSection);
  const items = statusItems({
    stream,
    log: log(new view.RowsViewT(10n, 0n, 0, false)),
    streams: true,
  });
  assert.equal(items[0]?.text, 'View paused, still capturing');
  assert.equal(items[0]?.dot, 'paused');
  assert.ok(items.some((item) => item.text === '48,310 lines'));
});

test('notices of a copy and a save', () => {
  const notices = section(
      view.Section.NoticesSection,
      new view.NoticesSectionT(
          view.CopyNotice.Done, 1n, false, view.SaveNotice.Saved, 1500n,
          '/home/saved.log'),
      view.NoticesSection);
  assert.deepEqual(
      texts({notices, streams: false}).slice(1),
      ['Saved 1.5 KB to saved.log', 'Copied 1 line']);
});

test('notices of a copy of a field, and of a filter', () => {
  const copied = (lines: bigint, cut: boolean, field: view.CopyField,
                  filter: boolean, values: bigint) =>
      texts({
        notices: section(
            view.Section.NoticesSection,
            new view.NoticesSectionT(
                view.CopyNotice.Done, lines, cut, view.SaveNotice.None, 0n,
                null, null, field, filter, values),
            view.NoticesSection),
        streams: false,
      }).at(-1);
  assert.equal(
      copied(3n, false, view.CopyField.Tag, false, 3n), 'Copied 3 tags');
  assert.equal(
      copied(1n, false, view.CopyField.Pid, false, 1n), 'Copied 1 PID');
  assert.equal(
      copied(10_000n, true, view.CopyField.File, false, 10_000n),
      'Copied the file names of the first 10,000 selected lines');
  assert.equal(
      copied(3n, false, view.CopyField.Tag, true, 2n),
      'Copied a filter of 2 tags');
  assert.equal(
      copied(10_000n, true, view.CopyField.Message, true, 1n),
      'Copied a filter of 1 message, from the first 10,000 selected lines');
  assert.equal(
      copied(2n, false, view.CopyField.Tag, true, 0n),
      'Not copied: no line has a tag');
});

test('the search in words', () => {
  const search = (made: view.SearchSectionT) =>
      section(view.Section.SearchSection, made, view.SearchSection);
  assert.equal(searchEmpty(undefined), 'No search yet');
  const running = search(new view.SearchSectionT(
      'x', true, false, null, view.SearchPhaseKind.Running, null, 1000n, 250n,
      [], new view.RowsViewT(3n)));
  assert.equal(
      searchNote(running), '3 matches so far, searched 250 of 1,000 rows');
  const none = search(new view.SearchSectionT(
      'x', true, false, null, view.SearchPhaseKind.Done, null, 1000n, 1000n,
      [], new view.RowsViewT(0n)));
  assert.equal(searchNote(none), '0 matches in 1,000 rows');
  assert.equal(searchEmpty(none), 'No matches');
});
