// A tab end to end, without VSCode: the relay, the program, and the page's
// bridge with the app, joined as postMessage would join them.

import assert from 'node:assert/strict';
import {existsSync, mkdtempSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {Program} from 'ivlogcat/node';
import {view, Viewer} from 'ivlogcat/web';

import type {Ask, TabCommand, TabSummary} from '../src/core/Protocol.js';
import {TabRelay} from '../src/core/TabRelay.js';
import {summaryOf} from '../webview/core/Summary.js';
import {ViewBridge} from '../webview/core/ViewBridge.js';

import {ENGINE, sectionThat, WASM} from './support.js';

const skip = existsSync(ENGINE) ? false : `no program at ${ENGINE}`;

/** As postMessage does: a copy, in a later task. */
function across<T>(deliver: (message: T) => void): (message: T) => void {
  return (message) => {
    const copy = structuredClone(message);
    setImmediate(() => deliver(copy));
  };
}

function writeLog(file: string, lines: number): void {
  writeFileSync(
      file,
      Array.from(
          {length: lines},
          (_, line) => `11-29 09:21:00.${
              String(line).padStart(3, '0')}  1234  5678 D Tag: a ${line}\n`)
          .join(''));
}

test('a tab opens its files, and asks the extension', {skip}, async () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'iv-vscode-'));
  const first = path.join(folder, 'a.log');
  const second = path.join(folder, 'b.log');
  writeLog(first, 200);
  writeLog(second, 50);

  const program = Program.start({program: ENGINE, threads: 2});
  const asked: Ask[] = [];
  const summaries: TabSummary[] = [];
  const commands: TabCommand[] = [];
  let bridge: ViewBridge|undefined;
  const relay = new TabRelay(
      {
        post: across((message) => bridge!.received(message)),
        toProgram: (kind, bytes) => program.send(kind, bytes),
        answer: async (ask) => {
          asked.push(ask);
          return ask.kind === 'chooseFiles' ? [second] : undefined;
        },
        setClipboard: () => {},
        summary: (summary) => summaries.push(summary),
        timings: () => {},
        setting: () => {},
      },
      {kind: 'files', paths: [first]});
  program.onMessage((kind, bytes) => relay.fromProgram(kind, bytes));
  bridge = new ViewBridge(
      across((message) => relay.fromView(message)),
      (command) => commands.push(command));
  const viewer = await Viewer.create(WASM, bridge, {streams: false});
  bridge.attach(viewer);
  try {
    viewer.send(new view.TableResizedT(
        view.PanelId.Log, 10, new view.TrackT(200, 20)));
    viewer.onState(() => {});
    relay.fromView({type: 'ready'});

    await sectionThat(
        viewer, view.LogSection, (log) => log.rows()!.rowCount() === 200n);
    assert.deepEqual(commands.map((command) => command.kind), ['openPaths']);
    const files = await sectionThat(
        viewer, view.FilesSection,
        (section) => section.phase() === view.FilesPhaseKind.Loaded);
    assert.deepEqual(summaryOf(files, undefined).files, [first]);

    viewer.send(new view.FilesBrowseT());
    const chosen = await sectionThat(
        viewer, view.FilesSection, (section) => section.arranging());
    assert.equal(chosen.ordering(0), second);
    assert.deepEqual(asked, [{kind: 'chooseFiles'}]);
  } finally {
    viewer.dispose();
    await program.close();
    rmSync(folder, {recursive: true, force: true});
  }
});

test('a tab given more files keeps its filters', {skip}, async () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'iv-vscode-'));
  const first = path.join(folder, 'a.log');
  const second = path.join(folder, 'b.log');
  writeLog(first, 200);
  writeLog(second, 50);

  const program = Program.start({program: ENGINE, threads: 2});
  let bridge: ViewBridge|undefined;
  const relay = new TabRelay(
      {
        post: across((message) => bridge!.received(message)),
        toProgram: (kind, bytes) => program.send(kind, bytes),
        answer: async () => undefined,
        setClipboard: () => {},
        summary: () => {},
        timings: () => {},
        setting: () => {},
      },
      {kind: 'files', paths: [first]});
  program.onMessage((kind, bytes) => relay.fromProgram(kind, bytes));
  bridge =
      new ViewBridge(across((message) => relay.fromView(message)), () => {});
  const viewer = await Viewer.create(WASM, bridge, {streams: false});
  bridge.attach(viewer);
  try {
    viewer.send(new view.TableResizedT(
        view.PanelId.Log, 10, new view.TrackT(200, 20)));
    relay.fromView({type: 'ready'});
    await sectionThat(
        viewer, view.LogSection, (log) => log.rows()!.rowCount() === 200n);

    // Lines "a 1", "a 10".."a 19" and "a 100".."a 199" of the first file.
    viewer.send(new view.QuickEditT(
        null, null, null, new view.MatchT('a 1', true)));
    viewer.send(new view.QuickApplyT());
    await sectionThat(
        viewer, view.LogSection, (log) => log.rows()!.rowCount() === 111n);

    // As Add Files does: the files there, and the new one.
    relay.command({kind: 'openPaths', paths: [first, second], arrange: false});
    // And 11 of the second's 50 lines.
    await sectionThat(
        viewer, view.LogSection, (log) => log.rows()!.rowCount() === 122n);
  } finally {
    viewer.dispose();
    await program.close();
    rmSync(folder, {recursive: true, force: true});
  }
});
