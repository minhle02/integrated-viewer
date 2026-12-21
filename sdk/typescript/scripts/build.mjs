// Puts what the webview build made into src/generated, compiles the package,
// and puts the module beside the compiled code. Run after the webview build:
// `npm run build` does both.

import {execFileSync} from 'node:child_process';
import {cpSync, existsSync, mkdirSync, rmSync} from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const made = process.env.IV_WEBVIEW_BUILD ??
    path.resolve(root, '../../build/webview-release/apps/logcat-webview');
const generated = path.join(root, 'src/generated');
const compiled = path.join(root, 'dist/src/generated');
const moduleFiles = ['iv_client.js', 'iv_client.wasm'];

if (!existsSync(path.join(made, 'iv_client.wasm'))) {
  console.error(`no webview build in ${made}: build the preset webview-release`);
  process.exit(1);
}

rmSync(path.join(root, 'dist'), {recursive: true, force: true});
rmSync(generated, {recursive: true, force: true});
mkdirSync(generated, {recursive: true});
cpSync(path.join(made, 'ts'), path.join(generated, 'fb'), {recursive: true});
for (const file of moduleFiles) {
  cpSync(path.join(made, file), path.join(generated, file));
}
cpSync(
    path.join(root, 'src/web/ClientModule.d.ts'),
    path.join(generated, 'iv_client.d.ts'));

execFileSync(
    process.execPath,
    [path.join(root, 'node_modules/typescript/bin/tsc'), '-p', root],
    {stdio: 'inherit'});

mkdirSync(compiled, {recursive: true});
for (const file of [...moduleFiles, 'iv_client.d.ts']) {
  cpSync(path.join(generated, file), path.join(compiled, file));
}
