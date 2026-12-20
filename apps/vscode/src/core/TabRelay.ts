// The extension's half of one tab, without VSCode: what passes between the
// webview and the program, and what waits until the page is ready.

import type {FrameKind} from 'ivlogcat/web';

import type {
  Ask, FromView, TabCommand, TabSummary, ToView,
} from './Protocol.js';

/** What a tab is opened on. */
export type TabSource =
    | {kind: 'files'; paths: string[]}
    | {kind: 'stream'}
    | {kind: 'empty'};

/** What the relay needs of the tab around it. */
export interface TabHost {
  post(message: ToView): void;
  toProgram(kind: FrameKind, bytes: Uint8Array): void;
  /** Settles with the answer, or fails with why there is none. */
  answer(ask: Ask): Promise<unknown>;
  setClipboard(text: string): void;
  summary(summary: TabSummary): void;
  timings(text: string): void;
  /** Keeps the text of a settings section, or removes it if null. */
  setting(section: string, text: string|null): void;
}

/** What a tab of this source asks of its page first. */
export function firstCommands(source: TabSource): TabCommand[] {
  return source.kind === 'files' && source.paths.length > 0 ?
      [{kind: 'openPaths', paths: source.paths, arrange: false}] :
      [];
}

/** Bytes that own their buffer, so that a message carries no more. */
function owned(bytes: Uint8Array): Uint8Array {
  const whole = bytes.byteOffset === 0 &&
      bytes.byteLength === bytes.buffer.byteLength;
  return whole ? bytes : bytes.slice();
}

export class TabRelay {
  readonly #host: TabHost;
  /** What waits for the page: it would be lost before. */
  #waiting: ToView[] = [];
  #ready = false;
  #closed = false;

  constructor(host: TabHost, source: TabSource) {
    this.#host = host;
    for (const command of firstCommands(source)) {
      this.command(command);
    }
  }

  get ready(): boolean {
    return this.#ready;
  }

  fromView(message: FromView): void {
    switch (message.type) {
      case 'ready': {
        this.#ready = true;
        const waiting = this.#waiting;
        this.#waiting = [];
        for (const each of waiting) {
          this.#host.post(each);
        }
        break;
      }
      case 'frame':
        if (!this.#closed) {
          this.#host.toProgram(message.kind, message.bytes);
        }
        break;
      case 'ask':
        this.#host.answer(message.ask)
            .then(
                (value) => this.#post({type: 'answer', id: message.id, value}),
                (error: unknown) => this.#post({
                  type: 'answer',
                  id: message.id,
                  error: error instanceof Error ? error.message : String(error),
                }));
        break;
      case 'clipboard':
        this.#host.setClipboard(message.text);
        break;
      case 'summary':
        this.#host.summary(message.summary);
        break;
      case 'timings':
        this.#host.timings(message.text);
        break;
      case 'setting':
        this.#host.setting(message.section, message.text);
        break;
    }
  }

  fromProgram(kind: FrameKind, bytes: Uint8Array): void {
    this.#post({type: 'frame', kind, bytes: owned(bytes)});
  }

  /** The program is gone. The page is told once. */
  programClosed(why: string): void {
    if (!this.#closed) {
      this.#closed = true;
      this.#post({type: 'closed', why});
    }
  }

  command(command: TabCommand): void {
    this.#post({type: 'command', command});
  }

  /** Another tab kept a settings section. The page loads it at its next write. */
  settingStored(section: string, text: string|null): void {
    this.#post({type: 'setting', section, text});
  }

  #post(message: ToView): void {
    if (this.#ready) {
      this.#host.post(message);
    } else {
      this.#waiting.push(message);
    }
  }
}
