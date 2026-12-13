// Builds the extension into dist/: the extension host's bundle, the page's
// bundle and stylesheet, the app's WebAssembly and the codicons. The SDK must
// be built first (`npm run build` in sdk/typescript).

import {cpSync, existsSync, mkdirSync, rmSync} from 'node:fs';
import {createRequire} from 'node:module';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

import * as esbuild from 'esbuild';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const dist = path.join(root, 'dist');
const require = createRequire(import.meta.url);
const watch = process.argv.includes('--watch');

const wasm = path.join(
    root, 'node_modules/ivlogcat/dist/src/generated/iv_client.wasm');
if (!existsSync(wasm)) {
  console.error(
      `no ${wasm}: build the SDK first (npm run build in sdk/typescript)`);
  process.exit(1);
}

rmSync(dist, {recursive: true, force: true});
mkdirSync(path.join(dist, 'codicons'), {recursive: true});
cpSync(wasm, path.join(dist, 'iv_client.wasm'));
cpSync(path.join(root, 'webview/viewer.css'), path.join(dist, 'viewer.css'));
const codicons =
    path.dirname(require.resolve('@vscode/codicons/dist/codicon.css'));
for (const file of ['codicon.css', 'codicon.ttf']) {
  cpSync(path.join(codicons, file), path.join(dist, 'codicons', file));
}

const common = {
  bundle: true,
  sourcemap: true,
  minify: !watch,
  logLevel: 'info',
};

const contexts = await Promise.all([
  esbuild.context({
    ...common,
    entryPoints: [path.join(root, 'src/extension.ts')],
    outfile: path.join(dist, 'extension.cjs'),
    platform: 'node',
    format: 'cjs',
    target: 'node20',
    external: ['vscode'],
    // The SDK finds its own program through import.meta.url, which the
    // extension never asks it to: it always names the program.
    logOverride: {'empty-import-meta': 'silent'},
  }),
  esbuild.context({
    ...common,
    entryPoints: [path.join(root, 'webview/Main.ts')],
    outfile: path.join(dist, 'webview.js'),
    platform: 'browser',
    format: 'esm',
    target: 'es2022',
    // The module's loader imports these only under Node.
    external: ['node:*'],
  }),
]);

if (watch) {
  await Promise.all(contexts.map((context) => context.watch()));
} else {
  await Promise.all(contexts.map((context) => context.rebuild()));
  await Promise.all(contexts.map((context) => context.dispose()));
}
