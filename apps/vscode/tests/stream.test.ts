// A tab of a stream end to end, without VSCode: the devices are known, one is
// chosen as the quick pick would, its log is shown, and saved through the
// extension.

import assert from 'node:assert/strict';
import {copyFile, stat} from 'node:fs/promises';
import {existsSync, mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {Program} from 'ivlogcat/node';
import {view, Viewer} from 'ivlogcat/web';

import type {Ask, TabSummary} from '../src/core/Protocol.js';
import {TabRelay} from '../src/core/TabRelay.js';
import {devicesOf, mayAsk} from '../webview/core/Devices.js';
import {summaryOf} from '../webview/core/Summary.js';
import {ViewBridge} from '../webview/core/ViewBridge.js';

import {fakeAdb} from './fakeAdb.js';
import {ENGINE, sectionThat, WASM} from './support.js';

const skip = existsSync(ENGINE) ? false : `no program at ${ENGINE}`;

function across<T>(deliver: (message: T) => void): (message: T) => void {
  return (message) => {
    const copy = structuredClone(message);
    setImmediate(() => deliver(copy));
  };
}

test('a tab streams a device, and saves its log', {skip}, async () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'iv-vscode-'));
  const log = '11-29 09:21:00.000  1234  5678 D Tag: live 0\n' +
      '11-29 09:21:00.001  1234  5678 D Tag: live 1\n';
  const adb = await fakeAdb(log);
  process.env['ANDROID_ADB_SERVER_PORT'] = String(adb.port);
  const saved = path.join(folder, 'saved.log');

  const program = Program.start({
    program: ENGINE,
    threads: 2,
    captureFolder: path.join(folder, 'captures'),
  });
  const asked: Ask['kind'][] = [];
  const summaries: TabSummary[] = [];
  let bridge: ViewBridge|undefined;
  const relay = new TabRelay(
      {
        post: across((message) => bridge!.received(message)),
        toProgram: (kind, bytes) => program.send(kind, bytes),
        answer: async (ask) => {
          asked.push(ask.kind);
          if (ask.kind === 'chooseSaveFile') {
            return saved;
          }
          if (ask.kind === 'copyFile') {
            await copyFile(ask.source, ask.destination);
            return (await stat(ask.destination)).size;
          }
          return undefined;
        },
        setClipboard: () => {},
        summary: (summary) => summaries.push(summary),
        timings: () => {},
        setting: () => {},
      },
      {kind: 'stream'});
  program.onMessage((kind, bytes) => relay.fromProgram(kind, bytes));
  bridge =
      new ViewBridge(across((message) => relay.fromView(message)), () => {});
  const viewer = await Viewer.create(WASM, bridge, {streams: true});
  bridge.attach(viewer);
  try {
    viewer.send(new view.TableResizedT(
        view.PanelId.Log, 10, new view.TrackT(200, 20)));
    relay.fromView({type: 'ready'});

    const listed = await sectionThat(viewer, view.StreamSection, mayAsk);
    assert.deepEqual(devicesOf(listed), [{serial: 'abc', status: 'ready'}]);

    // What the page does with the quick pick's answer.
    viewer.send(new view.DeviceChooseT('abc'));
    viewer.send(new view.StreamStartT());
    await sectionThat(
        viewer, view.LogSection,
        (section) => section.rows()!.rowCount() === 2n);
    const running = await sectionThat(
        viewer, view.StreamSection, (stream) => stream.canSave());
    const summary = summaryOf(undefined, running);
    assert.equal(summary.stream?.serial, 'abc');
    assert.equal(summary.stream?.running, true);

    viewer.send(new view.StreamSaveT());
    await sectionThat(
        viewer, view.NoticesSection,
        (notices) => notices.save() === view.SaveNotice.Saved);
    assert.deepEqual(asked, ['chooseSaveFile', 'copyFile']);
    assert.equal(readFileSync(saved, 'utf8'), log);
  } finally {
    viewer.dispose();
    await program.close();
    adb.close();
    delete process.env['ANDROID_ADB_SERVER_PORT'];
    rmSync(folder, {recursive: true, force: true});
  }
});
