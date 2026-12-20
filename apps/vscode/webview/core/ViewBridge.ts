// The page's half of one tab, without the DOM: the host a Viewer is given, and
// what comes from the extension. Messages go out through `post`.

import {type FrameKind, type Viewer, type ViewerHost} from 'ivlogcat/web';

import type {
  Ask, FromView, TabCommand, ToView,
} from '../../src/core/Protocol.js';

import {intentsOf} from './Commands.js';

interface Waiting {
  resolve(value: unknown): void;
  reject(error: Error): void;
}

export class ViewBridge implements ViewerHost {
  readonly #post: (message: FromView) => void;
  readonly #onCommand: (command: TabCommand) => void;
  readonly #asks = new Map<number, Waiting>();
  #nextAsk = 1;
  #viewer: Viewer|undefined;

  /** `onCommand` is told every command, after its intents are sent. */
  constructor(
      post: (message: FromView) => void,
      onCommand: (command: TabCommand) => void) {
    this.#post = post;
    this.#onCommand = onCommand;
  }

  attach(viewer: Viewer): void {
    this.#viewer = viewer;
  }

  send(kind: FrameKind, bytes: Uint8Array): void {
    this.#post({type: 'frame', kind, bytes});
  }

  async chooseFiles(): Promise<string[]> {
    const paths = await this.ask({kind: 'chooseFiles'});
    return Array.isArray(paths) ? paths.map(String) : [];
  }

  async chooseSaveFile(suggestedName: string): Promise<string|undefined> {
    const path = await this.ask({kind: 'chooseSaveFile', suggestedName});
    return typeof path === 'string' ? path : undefined;
  }

  async copyFile(source: string, destination: string): Promise<number> {
    return Number(await this.ask({kind: 'copyFile', source, destination}));
  }

  setClipboard(text: string): void {
    this.#post({type: 'clipboard', text});
  }

  /** The extension keeps the settings: the page has no storage of its own. */
  setting(section: string, text: string|null): void {
    this.#post({type: 'setting', section, text});
  }

  /** Asks the extension, and settles with its answer. */
  ask(ask: Ask): Promise<unknown> {
    const id = this.#nextAsk++;
    return new Promise((resolve, reject) => {
      this.#asks.set(id, {resolve, reject});
      this.#post({type: 'ask', id, ask});
    });
  }

  received(message: ToView): void {
    switch (message.type) {
      case 'frame':
        this.#viewer?.received(message.kind, message.bytes);
        break;
      case 'closed':
        this.#viewer?.closed(message.why);
        break;
      case 'answer': {
        const waiting = this.#asks.get(message.id);
        this.#asks.delete(message.id);
        if (message.error !== undefined) {
          waiting?.reject(new Error(message.error));
        } else {
          waiting?.resolve(message.value);
        }
        break;
      }
      case 'setting':
        this.#viewer?.settingStored(message.section, message.text);
        break;
      case 'command':
        for (const intent of intentsOf(message.command)) {
          this.#viewer?.send(intent);
        }
        this.#onCommand(message.command);
        break;
    }
  }
}
