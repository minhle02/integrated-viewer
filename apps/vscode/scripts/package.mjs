// Packages the extension for macOS on Apple silicon: builds dist/, puts the
// iv_engine of macos-release in bin/, and makes the .vsix with vsce. The SDK
// and the engine must be built first (see README.md).

import {spawnSync} from 'node:child_process';
import {chmodSync, cpSync, existsSync, mkdirSync, rmSync, statSync} from
    'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const repo = path.resolve(root, '../..');
const target = 'darwin-arm64';

if (`${process.platform}-${process.arch}` !== target) {
  console.error(`packages only for ${target}, on ${target}`);
  process.exit(1);
}
const engine = path.join(repo, 'build/macos-release/apps/engine/iv_engine');
if (!existsSync(engine)) {
  console.error(
      `no ${engine}: build it first (cmake --build --preset macos-release)`);
  process.exit(1);
}

function run(command, args) {
  const done = spawnSync(command, args, {cwd: root, stdio: 'inherit'});
  if (done.status !== 0) {
    process.exit(done.status ?? 1);
  }
}

run(process.execPath, [path.join(root, 'scripts/build.mjs')]);

const bin = path.join(root, 'bin');
rmSync(bin, {recursive: true, force: true});
mkdirSync(bin);
cpSync(engine, path.join(bin, 'iv_engine'));
chmodSync(path.join(bin, 'iv_engine'), 0o755);
cpSync(path.join(repo, 'LICENSE'), path.join(root, 'LICENSE'));

const vsce = path.join(root, 'node_modules/@vscode/vsce/vsce');
run(process.execPath, [
  vsce, 'package',
  '--target', target,
  // The bundles hold the SDK; node_modules is not shipped.
  '--no-dependencies',
  // There is no public repository: README's links stay as they are.
  '--allow-missing-repository',
  '--no-rewrite-relative-links',
]);

const name = (await import(path.join(root, 'package.json'), {
               with: {type: 'json'},
             })).default;
const vsix = path.join(root, `${name.name}-${target}-${name.version}.vsix`);
console.log(`${path.relative(root, vsix)}: ${
    (statSync(vsix).size / 1024).toFixed(0)} KB`);
