// Tests modules/platform/src/web/BrowserFileDrop.js in a fake page, under Node:
//
//   node BrowserFileDropTest.mjs <BrowserFileDrop.js>
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {beforeEach, test} from 'node:test';
import vm from 'node:vm';

const script = readFileSync(process.argv[2], 'utf8');

// The page: a window with a canvas in it, 10 to the right and 20 down. SDL
// listens on the canvas.
let page;
// What the script told the app.
let told;

const makePage = (accepts = true) => {
  const window = new EventTarget();
  const canvas = new EventTarget();
  canvas.getBoundingClientRect = () => ({left: 10, top: 20});
  const files = [];
  const names = new Map();
  let library;
  const context = vm.createContext({
    window,
    Module: {canvas},
    addToLibrary: (functions) => { library = functions; },
    ivFiles: files,
    ivDropDetach: null,
    stringToNewUTF8: (text) => {
      const address = names.size + 1;
      names.set(address, text);
      return address;
    },
    _free: (address) => names.set(address, null),
    _ivWebDragMoved: (drop, x, y) => told.push(['moved', drop, x, y]),
    _ivWebDragEnded: () => told.push(['ended']),
    _ivWebDropBegan: (drop, x, y) => {
      told.push(['began', x, y]);
      return accepts ? 1 : 0;
    },
    _ivWebDroppedFile: (drop, id, name, size, modified) =>
        told.push(['file', id, names.get(name), size, modified]),
    _ivWebDroppedFolder: (drop, name) => told.push(['folder', names.get(name)]),
    _ivWebDropDone: () => told.push(['done']),
  });
  vm.runInContext(script, context);
  library.ivWebDropAttach(7);
  return {window, canvas, files, names, detach: library.ivWebDropDetach};
};

// Gives an event to the window, then to the target if nothing stopped it, as a
// browser does on the way down. Whether SDL saw it, and whether the browser
// would do its own thing.
const give = (name, values, target = page.canvas) => {
  let seen = true;
  const event = new Event(name, {cancelable: true});
  const stop = event.stopImmediatePropagation.bind(event);
  event.stopImmediatePropagation = () => {
    seen = false;
    stop();
  };
  Object.defineProperty(event, 'target', {value: target});
  Object.assign(event, {clientX: 110, clientY: 220, relatedTarget: null}, values);
  page.window.dispatchEvent(event);
  return {sdlSaw: seen, browserActs: !event.defaultPrevented};
};

// A file whose bytes nobody may read.
const fileOf = (name, size = 5) => {
  const no = () => { throw new Error('the file was read'); };
  return {name, size, lastModified: 99, arrayBuffer: no, slice: no, stream: no,
          text: no};
};
const itemOf = (file) => ({
  kind: 'file',
  webkitGetAsEntry: () => ({isDirectory: false, name: file.name}),
  getAsFile: () => file,
});
const folderOf = (name) => ({
  kind: 'file',
  webkitGetAsEntry: () => ({isDirectory: true, name}),
  getAsFile: () => fileOf(name),
});
const transfer = (...items) => ({types: ['Files'], items});

beforeEach(() => {
  told = [];
  page = makePage();
});

test('a drag of files gives its place on the canvas, and SDL sees none', () => {
  const after = give('dragover', {dataTransfer: transfer()});
  assert.deepEqual(after, {sdlSaw: false, browserActs: false});
  assert.deepEqual(told, [['moved', 7, 100, 200]]);
});

test('a drag ends when it leaves the page, not between its elements', () => {
  give('dragleave', {dataTransfer: transfer(), relatedTarget: page.canvas});
  assert.deepEqual(told, []);
  give('dragleave', {dataTransfer: transfer()});
  assert.deepEqual(told, [['ended']]);
});

test('dropped files are kept, and not read', () => {
  const big = fileOf('로그.log', 10 * 2 ** 30);
  const small = fileOf('a.log');
  const after = give('drop', {dataTransfer: transfer(itemOf(big), itemOf(small))});
  assert.deepEqual(after, {sdlSaw: false, browserActs: false});
  assert.deepEqual(told, [
    ['ended'], ['began', 100, 200], ['file', 0, '로그.log', 10 * 2 ** 30, 99],
    ['file', 1, 'a.log', 5, 99], ['done']]);
  assert.equal(page.files[0], big);
  assert.equal(page.files[1], small);
  // Each name was given back.
  assert.ok([...page.names.values()].every((name) => name === null));
});

test('a folder gives its name alone', () => {
  give('drop', {dataTransfer: transfer(folderOf('logs'), itemOf(fileOf('a.log')))});
  assert.deepEqual(told.slice(2), [
    ['folder', 'logs'], ['file', 0, 'a.log', 5, 99], ['done']]);
  assert.equal(page.files.length, 1);
});

test('a drop that the app does not accept keeps nothing', () => {
  page = makePage(false);
  const after = give('drop', {dataTransfer: transfer(itemOf(fileOf('a.log')))});
  // Still not the browser's, which would leave the page to show the file.
  assert.deepEqual(after, {sdlSaw: false, browserActs: false});
  assert.deepEqual(told, [['ended'], ['began', 100, 200]]);
  assert.equal(page.files.length, 0);
});

test('a drag without files shows nothing and drops nothing', () => {
  const text = {types: ['text/plain'], items: [{kind: 'string'}]};
  assert.equal(give('dragover', {dataTransfer: text}).sdlSaw, false);
  assert.equal(give('drop', {dataTransfer: text}).sdlSaw, false);
  assert.deepEqual(told, [['ended']]);
  // An element of the site, such as a text field, gets its own.
  const field = new EventTarget();
  assert.deepEqual(give('drop', {dataTransfer: text}, field),
                   {sdlSaw: true, browserActs: true});
});

test('no event is taken once the app lets go', () => {
  page.detach();
  assert.equal(give('dragover', {dataTransfer: transfer()}).sdlSaw, true);
  assert.deepEqual(told, []);
});
