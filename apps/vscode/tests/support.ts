import {readFileSync} from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

import {type Section, type Viewer} from 'ivlogcat/web';

/** The folder of the extension. Tests run from out/tests. */
export const ROOT = fileURLToPath(new URL('../../', import.meta.url));

/** The release preset of this machine, as scripts/package.mjs takes it. */
const PRESET = process.platform === 'win32' ? 'windows-release' :
    process.platform === 'linux'            ? 'linux-musl-release' :
                                              'macos-release';

/** The program of a native build: IV_ENGINE_PROGRAM, or the preset's. */
export const ENGINE = process.env['IV_ENGINE_PROGRAM'] ??
    path.join(ROOT, '../../build', PRESET, 'apps/logcat-engine',
              process.platform === 'win32' ? 'iv_logcat_host.exe' : 'iv_logcat_host');

export const WASM = readFileSync(
    fileURLToPath(import.meta.resolve('ivlogcat/iv_client.wasm')));

/** The first section, newest ones included, that `is` takes. Or a failure. */
export function sectionThat<T extends Section>(
    viewer: Viewer, type: new () => T,
    is: (section: T) => boolean): Promise<T> {
  return new Promise((resolve, reject) => {
    const late = setTimeout(
        () => reject(new Error(`no such ${type.name} in 10 s`)), 10_000);
    let done = false;
    let stop: (() => void)|undefined;
    stop = viewer.onState((section) => {
      if (!done && section instanceof type && is(section)) {
        done = true;
        clearTimeout(late);
        stop?.();
        resolve(section);
      }
    });
    if (done) {
      stop();
    }
  });
}
