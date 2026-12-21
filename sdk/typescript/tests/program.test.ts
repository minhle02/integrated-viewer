// The whole of the SDK: a Viewer and the program iv_logcat_host joined in one
// process. The program is of a native build: IV_ENGINE_PROGRAM, or that of the
// preset macos-release.

import assert from 'node:assert/strict';
import {existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {copyFile, stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {Program} from '../src/node/index.js';
import {view, Viewer} from '../src/web/index.js';

import {fakeAdb} from './fakeAdb.js';
import {FakeHost, REPOSITORY, sectionThat, WASM} from './support.js';

const ENGINE = process.env['IV_ENGINE_PROGRAM'] ??
    path.join(REPOSITORY, 'build/macos-release/apps/logcat-engine/iv_logcat_host');
const skip = existsSync(ENGINE) ? false : `no program at ${ENGINE}`;

function messageOf(row: view.Row|null): string {
  return new TextDecoder().decode(row?.message()?.textArray() ?? undefined);
}

test('a file is opened, filtered and copied', {skip}, async () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'iv-sdk-'));
  const file = path.join(folder, 'a.log');
  writeFileSync(
      file,
      Array.from(
          {length: 200},
          (_, line) => `11-29 09:21:00.${
              String(line).padStart(3, '0')}  1234  5678 D Tag: a ${line}\n`)
          .join(''));

  const program = Program.start({program: ENGINE});
  const host = new FakeHost();
  host.send = (kind, bytes) => program.send(kind, bytes);
  const viewer = await Viewer.create(WASM, host, {streams: false});
  program.onMessage((kind, bytes) => viewer.received(kind, bytes));
  const ends: string[] = [];
  program.onClose((why) => ends.push(why));
  try {
    viewer.send(new view.TableResizedT(
        view.PanelId.Log, 10, new view.TrackT(200, 20)));
    viewer.send(new view.OpenPathsT([file], false));
    await sectionThat(viewer, view.LogSection, (log) => {
      const rows = log.rows()!;
      return rows.rowCount() === 200n && messageOf(rows.rows(0)) === 'a 0';
    });

    viewer.send(new view.QuickEditT(
        null, null, null, new view.MatchT('a 1', true)));
    viewer.send(new view.QuickApplyT());
    const filtered = await sectionThat(viewer, view.LogSection, (log) => {
      const rows = log.rows()!;
      return rows.rowCount() === 111n && messageOf(rows.rows(0)) === 'a 1';
    });
    assert.equal(filtered.rows()!.rows(0)!.message()!.spansLength(), 1);

    viewer.send(new view.RowPressedT(view.PanelId.Log, 0n, false));
    viewer.send(new view.RowPressedT(view.PanelId.Log, 2n, true));
    viewer.send(new view.CopySelectionT(view.PanelId.Log));
    await sectionThat(
        viewer, view.NoticesSection,
        (notices) => notices.copy() === view.CopyNotice.Done);
    assert.match(host.clipboard, /a 1\b[^]*a 10\b[^]*a 11\b/);
  } finally {
    viewer.dispose();
    await program.close();
    rmSync(folder, {recursive: true, force: true});
  }
  assert.deepEqual(ends, []);
});

test('a device is streamed, and its log saved', {skip}, async () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'iv-sdk-'));
  const log = '11-29 09:21:00.000  1234  5678 D Tag: live 0\n' +
      '11-29 09:21:00.001  1234  5678 D Tag: live 1\n';
  const adb = await fakeAdb(log);
  process.env['ANDROID_ADB_SERVER_PORT'] = String(adb.port);

  const program = Program.start(
      {program: ENGINE, captureFolder: path.join(folder, 'captures')});
  const host = new FakeHost();
  const saved = path.join(folder, 'saved.log');
  host.send = (kind, bytes) => program.send(kind, bytes);
  host.chooseSaveFile = async () => saved;
  host.copyFile = async (source, destination) => {
    await copyFile(source, destination);
    return (await stat(destination)).size;
  };
  const viewer = await Viewer.create(WASM, host, {streams: true});
  program.onMessage((kind, bytes) => viewer.received(kind, bytes));
  try {
    viewer.send(new view.TableResizedT(
        view.PanelId.Log, 10, new view.TrackT(200, 20)));
    await sectionThat(
        viewer, view.StreamSection, (stream) => stream.canStart());
    viewer.send(new view.StreamStartT());
    await sectionThat(
        viewer, view.LogSection,
        (section) => section.rows()!.rowCount() === 2n &&
            messageOf(section.rows()!.rows(1)) === 'live 1');
    await sectionThat(
        viewer, view.StreamSection, (stream) => stream.canSave());

    viewer.send(new view.StreamSaveT());
    const notices = await sectionThat(
        viewer, view.NoticesSection,
        (section) => section.save() === view.SaveNotice.Saved);
    assert.equal(notices.savedBytes(), BigInt(log.length));
    assert.equal(readFileSync(saved, 'utf8'), log);

    viewer.send(new view.StreamStopT());
    await sectionThat(
        viewer, view.StreamSection, (stream) => !stream.active());
  } finally {
    viewer.dispose();
    await program.close();
    adb.close();
    delete process.env['ANDROID_ADB_SERVER_PORT'];
    rmSync(folder, {recursive: true, force: true});
  }
});

test('a program that ends by itself says so, with its words', {skip},
     async () => {
       const program =
           Program.start({program: [ENGINE, '--not-an-option']});
       const why = await new Promise<string>(
           (resolve) => program.onClose(resolve));
       assert.match(why, /exit code 2/);
       assert.match(why, /unknown option --not-an-option/);
     });

test('the threads are passed on', {skip}, async () => {
  const refused = Program.start({program: ENGINE, threads: 0});
  const why =
      await new Promise<string>((resolve) => refused.onClose(resolve));
  assert.match(why, /--threads is a number from 1 to 256/);

  const ends: string[] = [];
  const program = Program.start({program: ENGINE, threads: 2});
  program.onClose((why) => ends.push(why));
  await new Promise((resolve) => setTimeout(resolve, 200));
  await program.close();
  assert.deepEqual(ends, []);
});

test('a program that cannot run says so', async () => {
  const program = Program.start({program: '/nowhere/iv_logcat_host'});
  const why =
      await new Promise<string>((resolve) => program.onClose(resolve));
  assert.match(why, /cannot run the program/);
  await program.close();
});

test('a viewer may send no frame but of the engine and streams', {skip},
     async () => {
       const program = Program.start({program: ENGINE});
       assert.throws(() => program.send(2, new Uint8Array(1)), RangeError);
       await program.close();
     });
