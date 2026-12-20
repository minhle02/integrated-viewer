import {readFileSync} from 'node:fs';
import {fileURLToPath} from 'node:url';

import {type Section, type Viewer, type ViewerHost} from '../src/web/index.js';

export const WASM =
    readFileSync(new URL('../src/generated/iv_client.wasm', import.meta.url));

/** The repository. Tests run from sdk/typescript/dist/tests. */
export const REPOSITORY =
    fileURLToPath(new URL('../../../../', import.meta.url));

/** A host that keeps what it is asked, and answers as the test says. */
export class FakeHost implements ViewerHost {
  readonly sent: {kind: number; bytes: Uint8Array}[] = [];
  files: string[] = [];
  clipboard = '';
  /** What the app asked to keep of its settings, in order. */
  readonly settings: {section: string; text: string|null}[] = [];

  send(kind: number, bytes: Uint8Array): void {
    this.sent.push({kind, bytes});
  }
  async chooseFiles(): Promise<string[]> {
    return this.files;
  }
  async chooseSaveFile(_suggestedName: string): Promise<string|undefined> {
    return undefined;
  }
  async copyFile(_source: string, _destination: string): Promise<number> {
    throw new Error('nothing to copy');
  }
  setClipboard(text: string): void {
    this.clipboard = text;
  }
  setting(section: string, text: string|null): void {
    this.settings.push({section, text});
  }
}

/** The first section, newest ones included, that i_is takes. Or a failure. */
export function sectionThat<T extends Section>(
    viewer: Viewer, type: new () => T, is: (section: T) => boolean): Promise<T> {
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
    // Taken at once, before there was anything to stop with.
    if (done) {
      stop();
    }
  });
}
