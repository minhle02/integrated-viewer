// The settings of the viewer: what the extension keeps in globalState, and the
// way they go to the page and back.

import assert from 'node:assert/strict';
import test from 'node:test';

import {Viewer} from 'ivlogcat/web';

import type {FromView, ToView} from '../src/core/Protocol.js';
import {type Memento, MOST_BYTES, Settings} from '../src/core/Settings.js';
import {TabRelay} from '../src/core/TabRelay.js';
import {ViewBridge} from '../webview/core/ViewBridge.js';

import {WASM} from './support.js';

/** A globalState in memory. */
class FakeMemento implements Memento {
  readonly values = new Map<string, unknown>();

  keys(): readonly string[] {
    return [...this.values.keys()];
  }
  get<T>(key: string): T|undefined {
    return this.values.get(key) as T | undefined;
  }
  async update(key: string, value: unknown): Promise<void> {
    if (value === undefined) {
      this.values.delete(key);
    } else {
      this.values.set(key, value);
    }
  }
}

test('the sections are those of the profile, without .bad', () => {
  const state = new FakeMemento();
  state.values.set('iv:default:logcat.ui', 'a = 1\n');
  state.values.set('iv:default:logcat.filters', '');
  state.values.set('iv:default:logcat.ui.bad', 'a = =\n');
  state.values.set('iv:other:logcat.ui', 'other\n');
  state.values.set('iv:default:Bad Name', 'x\n');
  state.values.set('iv:default:logcat.number', 7);
  state.values.set('unrelated', 'x');
  assert.deepEqual(new Settings(state).sections(), {
    'logcat.ui': 'a = 1\n',
    'logcat.filters': '',
  });
});

test('a section is kept under the name of the profile, and removed by null', async () => {
  const state = new FakeMemento();
  const settings = new Settings(state);
  assert.equal(settings.keep('logcat.ui', 'a = 1\n'), true);
  assert.equal(state.get('iv:default:logcat.ui'), 'a = 1\n');
  assert.equal(settings.keep('logcat.ui', 'a = 2\n'), true);
  assert.equal(state.get('iv:default:logcat.ui'), 'a = 2\n');
  assert.equal(settings.keep('logcat.ui.bad', 'a = =\n'), true);
  assert.equal(state.get('iv:default:logcat.ui.bad'), 'a = =\n');
  assert.equal(settings.keep('logcat.ui', null), true);
  assert.equal(state.values.has('iv:default:logcat.ui'), false);
  assert.equal(state.values.has('iv:default:logcat.ui.bad'), true);
});

test('what is not a section of the profile is not kept', () => {
  const state = new FakeMemento();
  state.values.set('unrelated', 'kept');
  const settings = new Settings(state);
  for (const section of ['', 'Logcat', 'a b', 'a..b', '.a', 'a.', 'a/b',
                         '../x', 'a:b', 7, undefined, null]) {
    assert.equal(settings.keep(section, 'x = 1\n'), false, String(section));
  }
  assert.equal(settings.keep('logcat.ui', 7), false);
  assert.equal(settings.keep('logcat.ui', undefined), false);
  assert.equal(settings.keep('logcat.ui', 'x'.repeat(MOST_BYTES + 1)), false);
  assert.equal(settings.keep('logcat.ui', 'x'.repeat(MOST_BYTES)), true);
  assert.deepEqual([...state.values.keys()].sort(),
                   ['iv:default:logcat.ui', 'unrelated']);
});

test('a setting of the page goes to the host of the relay', () => {
  const kept: {section: string; text: string|null}[] = [];
  const relay = new TabRelay(
      {
        post: () => {},
        toProgram: () => {},
        answer: () => Promise.reject(new Error('no')),
        setClipboard: () => {},
        summary: () => {},
        timings: () => {},
        setting: (section, text) => kept.push({section, text}),
      },
      {kind: 'empty'});
  relay.fromView({type: 'setting', section: 'logcat.ui', text: 'a = 1\n'});
  relay.fromView({type: 'setting', section: 'logcat.ui', text: null});
  assert.deepEqual(kept, [
    {section: 'logcat.ui', text: 'a = 1\n'},
    {section: 'logcat.ui', text: null},
  ]);
});

test('the bridge of the page posts a setting', () => {
  const posted: FromView[] = [];
  const bridge = new ViewBridge((message) => posted.push(message), () => {});
  bridge.setting('logcat.ui', 'a = 1\n');
  bridge.setting('logcat.ui', null);
  assert.deepEqual(posted, [
    {type: 'setting', section: 'logcat.ui', text: 'a = 1\n'},
    {type: 'setting', section: 'logcat.ui', text: null},
  ]);
});

test('a section that is not TOML is set aside in globalState', async () => {
  const state = new FakeMemento();
  state.values.set('iv:default:logcat.ui', 'this is = = not toml');
  state.values.set('iv:default:logcat.keep', 'a = 1\n');
  const settings = new Settings(state);

  const relay = new TabRelay(
      {
        post: (_message: ToView) => {},
        toProgram: () => {},
        answer: () => Promise.reject(new Error('no')),
        setClipboard: () => {},
        summary: () => {},
        timings: () => {},
        setting: (section, text) => settings.keep(section, text),
      },
      {kind: 'empty'});
  const bridge = new ViewBridge(
      (message) => relay.fromView(structuredClone(message)), () => {});
  const viewer = await Viewer.create(
      WASM, bridge, {streams: false, settings: settings.sections()});
  bridge.attach(viewer);
  viewer.dispose();

  assert.equal(state.get('iv:default:logcat.ui.bad'), 'this is = = not toml');
  assert.equal(state.values.has('iv:default:logcat.ui'), false);
  assert.equal(state.get('iv:default:logcat.keep'), 'a = 1\n');
  assert.deepEqual(settings.sections(), {'logcat.keep': 'a = 1\n'});
});

test('the other tabs are told what one tab keeps, but not a .bad section', () => {
  const settings = new Settings(new FakeMemento());
  const told: {section: string; text: string|null; from: unknown}[] = [];
  const stop = settings.onKept(
      (section, text, from) => told.push({section, text, from}));
  const tab = {};
  settings.keep('logcat.ui', 'a = 1\n', tab);
  settings.keep('logcat.ui', null, tab);
  settings.keep('logcat.ui.bad', 'a = =\n', tab);
  settings.keep('Bad Name', 'a = 1\n', tab);
  stop();
  settings.keep('logcat.ui', 'a = 2\n', tab);
  assert.deepEqual(told, [
    {section: 'logcat.ui', text: 'a = 1\n', from: tab},
    {section: 'logcat.ui', text: null, from: tab},
  ]);
});

test('the relay posts a section that another tab kept', () => {
  const posted: ToView[] = [];
  const relay = new TabRelay(
      {
        post: (message) => posted.push(message),
        toProgram: () => {},
        answer: () => Promise.reject(new Error('no')),
        setClipboard: () => {},
        summary: () => {},
        timings: () => {},
        setting: () => {},
      },
      {kind: 'empty'});
  relay.fromView({type: 'ready'});
  posted.length = 0;
  relay.settingStored('logcat.ui', 'a = 1\n');
  relay.settingStored('logcat.ui', null);
  assert.deepEqual(posted, [
    {type: 'setting', section: 'logcat.ui', text: 'a = 1\n'},
    {type: 'setting', section: 'logcat.ui', text: null},
  ]);
});

test('the bridge gives the viewer a section that another tab kept', async () => {
  const bridge = new ViewBridge(() => {}, () => {});
  const viewer = await Viewer.create(
      WASM, bridge, {streams: false, settings: {'logcat.ui': 'a = 1\n'}});
  bridge.attach(viewer);
  // The app takes it in. Nothing shows it, so this checks that the call
  // reaches the module and does not throw.
  bridge.received({type: 'setting', section: 'logcat.ui', text: 'a = 2\n'});
  bridge.received({type: 'setting', section: 'logcat.ui', text: null});
  viewer.flushSettings();
  viewer.dispose();
});
