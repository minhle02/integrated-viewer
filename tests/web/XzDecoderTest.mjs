// Tests apps/web-common/XzDecoder.js, the decoder that the web pages load, as
// the build writes it, under Node:
//
//   node XzDecoderTest.mjs <XzDecoder.js> <folder>
//
// The folder has app.wasm (a WebAssembly module), app.data and empty, each with
// its .xz beside it, as cmake/XzPack.cmake packs a web app's files.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import path from 'node:path';
import {test} from 'node:test';
import vm from 'node:vm';

const [decoderPath, folder] = process.argv.slice(2);
// As a page's <script>: it sets globalThis.ivXz.
vm.runInThisContext(readFileSync(decoderPath, 'utf8'), {filename: decoderPath});
const {ivXz} = globalThis;

const read = (name) => new Uint8Array(readFileSync(path.join(folder, name)));
const bytesOf = (buffer) => new Uint8Array(buffer);

// Serves the folder; a file that is not there is a 404.
const serveFolder = async (url) => {
  try {
    const bytes = read(url);
    return new Response(bytes, {headers: {'Content-Length': String(bytes.length)}});
  } catch {
    return new Response('', {status: 404, statusText: 'Not Found'});
  }
};

test('unpacks each file to the bytes that were packed', async () => {
  for (const name of ['app.wasm', 'app.data', 'empty']) {
    const unpacked = await ivXz.unpack(read(name + '.xz'));
    assert.ok(unpacked instanceof ArrayBuffer, name);
    assert.deepEqual(bytesOf(unpacked), read(name), name);
  }
});

test('refuses a file with a damaged byte', async () => {
  const bytes = read('app.data.xz');
  bytes[bytes.length >> 1] ^= 0xFF;
  await assert.rejects(ivXz.unpack(bytes), /damaged data/);
});

test('refuses a file that is cut short', async () => {
  const bytes = read('app.data.xz');
  await assert.rejects(ivXz.unpack(bytes.subarray(0, bytes.length - 100)),
                       /not an xz file/);
});

test('refuses bytes that are not xz', async () => {
  await assert.rejects(ivXz.unpack(read('app.data')), /not an xz file/);
  await assert.rejects(ivXz.unpack(new Uint8Array(0)), /not an xz file/);
});

test('fetches a file and follows its download', async () => {
  globalThis.fetch = serveFolder;
  const total = read('app.data.xz').length;
  const seen = [];
  const unpacked = await ivXz.fetch('app.data.xz', (received, all) => seen.push([received, all]));
  assert.deepEqual(bytesOf(unpacked), read('app.data'));
  assert.deepEqual(seen.at(-1), [total, total]);
});

test('names the file that cannot be fetched or unpacked', async () => {
  globalThis.fetch = serveFolder;
  await assert.rejects(ivXz.fetch('missing.xz'), /^Error: missing\.xz: 404 Not Found$/);
  await assert.rejects(ivXz.fetch('missing.xz'), (error) => error.status === 404);
  await assert.rejects(ivXz.fetch('app.data'), /^Error: app\.data: not an xz file$/);
});

test('gives an app to Emscripten through its Module', async () => {
  globalThis.fetch = serveFolder;
  const statuses = [];
  const Module = {};
  await ivXz.load(Module, {wasm: 'app.wasm.xz', data: 'app.data.xz'},
                  (text) => statuses.push(text));

  const total = read('app.wasm.xz').length + read('app.data.xz').length;
  const megabytes = (total / 1e6).toFixed(1);
  assert.equal(statuses.at(-2), `Loading… ${megabytes} / ${megabytes} MB`);
  assert.equal(statuses.at(-1), 'Starting…');

  // The data once, as an ArrayBuffer: Emscripten refuses any other kind.
  const data = Module.getPreloadedPackage('app.data', 0);
  assert.equal(data.constructor.name, 'ArrayBuffer');
  assert.deepEqual(bytesOf(data), read('app.data'));
  assert.equal(Module.getPreloadedPackage('app.data', 0), null);

  // The module, compiled from app.wasm: here, the decoder's own module.
  const {instance, module} = await new Promise((resolve) => {
    Module.instantiateWasm({env: {emscripten_notify_memory_growth: () => {}}},
                           (instance, module) => resolve({instance, module}));
  });
  assert.ok(module instanceof WebAssembly.Module);
  assert.equal(typeof instance.exports.ivXzUnpack, 'function');
});

test('stops the app when its module cannot start', async () => {
  globalThis.fetch = serveFolder;
  const Module = {};
  await ivXz.load(Module, {wasm: 'app.wasm.xz', data: 'app.data.xz'});
  const reason = await new Promise((resolve) => {
    Module.onAbort = resolve;
    // Without the import that the module needs.
    Module.instantiateWasm({}, () => resolve('started'));
  });
  assert.match(reason, /^could not start app\.wasm\.xz: /);
});

test('loads the files that the page names, and no other', async () => {
  const asked = [];
  globalThis.fetch = (url) => {
    asked.push(url);
    return serveFolder(url.replace(/-[0-9a-f]{6}\./, '.'));
  };
  await ivXz.load({}, {wasm: 'app-a07e42.wasm.xz', data: 'app-5bd210.data.xz'});
  assert.deepEqual(asked.sort(), ['app-5bd210.data.xz', 'app-a07e42.wasm.xz']);
});

test('tells that a file of the page is missing', async () => {
  globalThis.fetch = serveFolder;
  await assert.rejects(ivXz.load({}, {wasm: 'app.wasm.xz', data: 'gone.data.xz'}),
                       (error) => error.status === 404 && /^gone\.data\.xz: 404/.test(error.message));
});
