// Packages the extension for one platform: builds dist/, puts that platform's
// iv_logcat_host in bin/, and makes the .vsix with vsce. The SDK and the engine
// must be built first (see README.md).
//
//   node scripts/package.mjs [--target <target>] [--engine <path>]
//
// The target is that of the machine it runs on unless one is given. The engine
// is taken from the build of the target's preset unless a path is given, such
// as one copied out of the Docker volume of scripts/linux_build.sh.
//
// Only darwin-arm64 has been packaged and tried. The others are a template,
// to be checked on their machines.

import {spawnSync} from 'node:child_process';
import {
  chmodSync, closeSync, cpSync, existsSync, mkdirSync, openSync, readFileSync,
  readSync, rmSync, statSync,
} from 'node:fs';
import path from 'node:path';
import {parseArgs} from 'node:util';
import {fileURLToPath} from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const repo = path.resolve(root, '../..');

/**
 * Each target vsce knows, and how its engine is built. Linux takes the static
 * musl build, so that one binary runs on every distribution (ARCHITECTURE.md
 * §4); it is built on Alpine, or in a container by scripts/linux_build.sh.
 */
const TARGETS = {
  'darwin-arm64': {preset: 'macos-release', exe: 'iv_logcat_host'},
  'linux-x64': {preset: 'linux-musl-release', exe: 'iv_logcat_host'},
  'linux-arm64': {preset: 'linux-musl-release', exe: 'iv_logcat_host'},
  'win32-x64': {preset: 'windows-release', exe: 'iv_logcat_host.exe'},
};

function fail(message) {
  console.error(message);
  process.exit(1);
}

const {values: options} = parseArgs({
  options: {
    target: {type: 'string'},
    engine: {type: 'string'},
  },
});
const host = `${process.platform}-${process.arch}`;
const target = options.target ?? host;
const plan = TARGETS[target];
if (!plan) {
  fail(`no target ${target}: one of ${Object.keys(TARGETS).join(', ')}`);
}
// The engine of another machine's build is not on this one.
if (target !== host && !options.engine) {
  fail(`${target} is not this machine (${host}): give its iv_logcat_host with ` +
       '--engine <path>');
}
const engine = path.resolve(
    options.engine ??
    path.join(repo, 'build', plan.preset, 'apps', 'logcat-engine', plan.exe));
if (!existsSync(engine)) {
  fail(`no ${engine}: build it first (cmake --preset ${plan.preset} && ` +
       `cmake --build --preset ${plan.preset} --target iv_logcat_host)`);
}

/**
 * The format and CPU of a program, from its header: Mach-O, ELF or PE, and
 * x64 or arm64. Undefined for anything else.
 */
function kindOf(file) {
  const fd = openSync(file, 'r');
  try {
    const head = Buffer.alloc(4096);
    const size = readSync(fd, head, 0, head.length, 0);
    if (size >= 8 && head.readUInt32LE(0) === 0xfeedfacf) {
      const cpu = head.readUInt32LE(4);
      return `darwin-${cpu === 0x0100000c ? 'arm64' :
                       cpu === 0x01000007 ? 'x64' : '?'}`;
    }
    if (size >= 20 && head.toString('latin1', 0, 4) === '\x7fELF') {
      const machine = head.readUInt16LE(18);
      return `linux-${machine === 183 ? 'arm64' :
                      machine === 62  ? 'x64' : '?'}`;
    }
    if (size >= 64 && head.toString('latin1', 0, 2) === 'MZ') {
      const pe = head.readUInt32LE(60);
      const signature = head.toString('latin1', pe, pe + 4);
      if (pe + 6 <= size && signature === 'PE\0\0') {
        const machine = head.readUInt16LE(pe + 4);
        return `win32-${machine === 0xaa64 ? 'arm64' :
                        machine === 0x8664 ? 'x64' : '?'}`;
      }
    }
    return undefined;
  } finally {
    closeSync(fd);
  }
}

const kind = kindOf(engine);
if (kind !== target) {
  fail(`${engine} is a program for ${kind ?? 'nothing known'}, not ${target}`);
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
const packaged = path.join(bin, plan.exe);
cpSync(engine, packaged);
// The mode goes into the .vsix, and is kept when it is installed. Windows has
// none to set; a package for Linux or macOS made on Windows would lack it.
if (process.platform !== 'win32') {
  chmodSync(packaged, 0o755);
} else if (!target.startsWith('win32')) {
  console.warn(`${target} packaged on Windows: iv_logcat_host is not executable`);
}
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

const name =
    JSON.parse(readFileSync(path.join(root, 'package.json'), 'utf8'));
const vsix = path.join(root, `${name.name}-${target}-${name.version}.vsix`);
console.log(`${path.relative(root, vsix)}: ${
    (statSync(vsix).size / 1024).toFixed(0)} KB`);
