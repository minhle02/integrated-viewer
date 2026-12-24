import assert from 'node:assert/strict';
import test from 'node:test';

import {FrameKind, type Section, view, Viewer} from '../src/web/index.js';

import {FakeHost, sectionThat, WASM} from './support.js';

test('each section is told, and at once to one who comes later', async () => {
  const viewer =
      await Viewer.create(WASM, new FakeHost(), {streams: false});
  const told = new Set<Function>();
  viewer.onState((section) => told.add(section.constructor));
  assert.equal(told.size, 8);
  viewer.dispose();
});

test('the user colors come from the app: 8 hues in 5 shades', async () => {
  const viewer =
      await Viewer.create(WASM, new FakeHost(), {streams: false});
  const colors = await sectionThat(
      viewer, view.UserColorsSection, () => true);
  assert.equal(colors.huesLength(), 8);
  assert.equal(colors.hues(5), 'Blue');
  assert.equal(colors.shadesLength(), 5);
  assert.equal(colors.trueShade(), 2);
  assert.equal(colors.swatchesLength(), 40);
  // Blue, the true color, and the white text on it.
  assert.equal(colors.swatches(2 * 8 + 5)!.rgb(), 0x0000ff);
  assert.equal(colors.swatches(2 * 8 + 5)!.ink(), 0xffffff);
  viewer.dispose();
});

test('paths of Windows are given with slashes, and put in order', async () => {
  const viewer =
      await Viewer.create(WASM, new FakeHost(), {streams: false});
  viewer.send(new view.OpenPathsT(
      ['C:\\logs\\b.log', 'C:\\logs\\a.log'], true));
  const files = await sectionThat(
      viewer, view.FilesSection, (section) => section.arranging());
  assert.equal(files.ordering(0), 'C:/logs/a.log');
  assert.equal(files.ordering(1), 'C:/logs/b.log');
  viewer.dispose();
});

test('the files asked of the host are taken', async () => {
  const host = new FakeHost();
  host.files = ['/logs/a.log'];
  const viewer = await Viewer.create(WASM, host, {streams: false});
  viewer.send(new view.FilesBrowseT());
  const files = await sectionThat(
      viewer, view.FilesSection, (section) => section.arranging());
  assert.equal(files.ordering(0), '/logs/a.log');
  viewer.dispose();
});

test('to open is to ask the program', async () => {
  const host = new FakeHost();
  const viewer = await Viewer.create(WASM, host, {streams: false});
  assert.equal(host.sent.length, 0);
  viewer.send(new view.OpenPathsT(['/logs/a.log'], false));
  assert.equal(host.sent.length, 1);
  assert.equal(host.sent[0]!.kind, FrameKind.EngineMessage);
  viewer.closed('the test');
  viewer.dispose();
});

test('a listener may dispose, and nothing is told or asked after', async () => {
  const host = new FakeHost();
  const viewer = await Viewer.create(WASM, host, {streams: false});
  let count = 0;
  let replayed = false;
  viewer.onState((section: Section) => {
    if (replayed && section instanceof view.FilesSection) {
      viewer.dispose();
    }
    count += replayed ? 1 : 0;
  });
  replayed = true;
  viewer.send(new view.OpenPathsT(['/logs/a.log'], true));
  assert.equal(count, 1);
  viewer.send(new view.OpenPathsT(['/logs/b.log'], false));
  assert.equal(count, 1);
  assert.equal(host.sent.length, 0);
});

test('what is not an intent is refused', async () => {
  const viewer =
      await Viewer.create(WASM, new FakeHost(), {streams: false});
  assert.throws(() => viewer.send(new view.TrackT(1, 1) as never), TypeError);
  viewer.dispose();
});

test('settings that are given are read, and leave the host alone', async () => {
  const host = new FakeHost();
  const viewer = await Viewer.create(WASM, host, {
    streams: false,
    settings: {'logcat.ui': 'wrapLines = true\n', 'logcat.日本': 'a = 1\n'},
  });
  viewer.flushSettings();
  assert.deepEqual(host.settings, []);
  viewer.dispose();
  assert.deepEqual(host.settings, []);
});

test('a section that is not TOML is set aside, as .bad', async () => {
  const host = new FakeHost();
  const viewer = await Viewer.create(WASM, host, {
    streams: false,
    settings: {'logcat.ui': 'this is = = not toml', 'logcat.keep': 'a = 1\n'},
  });
  assert.deepEqual(host.settings, [
    {section: 'logcat.ui.bad', text: 'this is = = not toml'},
    {section: 'logcat.ui', text: null},
  ]);
  viewer.dispose();
});

test('a host that keeps no settings may leave setting out', async () => {
  const host = new FakeHost();
  (host as {setting?: unknown}).setting = undefined;
  const viewer = await Viewer.create(
      WASM, host, {streams: false, settings: {'logcat.ui': 'x = = 1'}});
  viewer.dispose();
});
