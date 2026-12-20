// One editor tab: its webview, its program, and the relay between them.

import {copyFile, stat} from 'node:fs/promises';
import {homedir} from 'node:os';
import path from 'node:path';

import {type FrameKind, Program} from 'ivlogcat/node';
import * as vscode from 'vscode';

import {filesOf, titleOf} from '../core/Labels.js';
import {OpenTimes} from '../core/OpenTimes.js';
import type {
  Ask, FromView, TabCommand, TabSummary, ToView,
} from '../core/Protocol.js';
import type {Settings} from '../core/Settings.js';
import {type TabHost, TabRelay, type TabSource} from '../core/TabRelay.js';

import type {Output} from './Output.js';
import {viewerHtml, viewRoot} from './ViewerHtml.js';

/** The webview type of a tab, for menus and keys. */
export const VIEW_TYPE = 'ivlogcat.viewer';

/** What a tab needs of whoever holds it. */
export interface TabParent {
  readonly extensionUri: vscode.Uri;
  readonly output: Output;
  /** The settings of the user, which are the same in every tab. */
  readonly settings: Settings;
  /** The program, and its settings, for a tab of this source. */
  programFor(source: TabSource): {program: string; threads: number;
                                   captureFolder?: string};
  /** Asks of a tab that only the holder answers, such as for a device. */
  answer(tab: ViewerTab, ask: Ask): Promise<unknown>|undefined;
  changed(tab: ViewerTab): void;
  activated(tab: ViewerTab, active: boolean): void;
  closed(tab: ViewerTab): void;
  reopen(tab: ViewerTab): void;
}

export function panelOptions(extension: vscode.Uri):
    vscode.WebviewPanelOptions&vscode.WebviewOptions {
  return {
    enableScripts: true,
    retainContextWhenHidden: true,
    enableFindWidget: false,
    localResourceRoots: [viewRoot(extension)],
  };
}

let nextId = 1;

export class ViewerTab implements TabHost {
  readonly id = nextId++;
  readonly panel: vscode.WebviewPanel;
  readonly source: TabSource;
  readonly #parent: TabParent;
  readonly #relay: TabRelay;
  readonly #program: Program;
  #summary: TabSummary|undefined;
  /**
   * Only a tab made with files is timed: a stream has no end of loading, and
   * an empty tab waits for the user.
   */
  readonly #times: OpenTimes|undefined;
  /** Takes away the listener for the settings that other tabs keep. */
  readonly #stopSettings: () => void;
  #closed = false;

  /** Takes the panel, whether new, restored or of a custom editor. */
  constructor(
      parent: TabParent, panel: vscode.WebviewPanel, source: TabSource) {
    this.#parent = parent;
    this.panel = panel;
    this.source = source;
    this.#times = source.kind === 'files' && source.paths.length > 0 ?
        new OpenTimes(performance.now()) :
        undefined;
    this.#relay = new TabRelay(this, source);
    // Before the page gets its sections: what another tab keeps after that
    // waits in the relay until the page is ready.
    this.#stopSettings = parent.settings.onKept((section, text, from) => {
      if (from !== this) {
        this.#relay.settingStored(section, text);
      }
    });

    const settings = parent.programFor(source);
    this.#program = Program.start({...settings, logLevel: 'info'});
    this.#program.onMessage(
        (kind, bytes) => this.#relay.fromProgram(kind, bytes));
    this.#program.onLog((record) => parent.output.record(record, this.title));
    this.#program.onClose((why) => this.#programClosed(why));

    panel.title = this.title;
    const logo = vscode.Uri.joinPath(parent.extensionUri, 'media', 'logo.svg');
    panel.iconPath = {light: logo, dark: logo};
    panel.webview.options = panelOptions(parent.extensionUri);
    panel.webview.html = viewerHtml(
        panel.webview, parent.extensionUri, source.kind === 'stream',
        parent.settings.sections());
    panel.webview.onDidReceiveMessage(
        (message: FromView) => this.#relay.fromView(message));
    panel.onDidChangeViewState(
        ({webviewPanel}) => parent.activated(this, webviewPanel.active));
    panel.onDidDispose(() => this.#close());
  }

  get title(): string {
    return titleOf(this.source, this.#summary);
  }

  /** What the page last said of what it shows. */
  get latest(): TabSummary|undefined {
    return this.#summary;
  }

  /** The files it shows, or the capture of its stream. */
  get files(): string[] {
    return filesOf(this.source, this.#summary);
  }

  command(command: TabCommand): void {
    this.#relay.command(command);
  }

  reveal(): void {
    this.panel.reveal();
  }

  // TabHost.

  post(message: ToView): void {
    void this.panel.webview.postMessage(message);
  }

  toProgram(kind: FrameKind, bytes: Uint8Array): void {
    this.#program.send(kind, bytes);
  }

  async answer(ask: Ask): Promise<unknown> {
    const held = this.#parent.answer(this, ask);
    if (held !== undefined) {
      return held;
    }
    switch (ask.kind) {
      case 'chooseFiles': {
        const uris = await vscode.window.showOpenDialog({
          canSelectMany: true,
          openLabel: 'Open',
          title: 'Open log files',
        });
        return (uris ?? []).map((uri) => uri.fsPath);
      }
      case 'chooseSaveFile': {
        const uri = await vscode.window.showSaveDialog({
          defaultUri: vscode.Uri.file(path.join(homedir(), ask.suggestedName)),
          title: 'Save the log',
        });
        return uri?.fsPath;
      }
      case 'copyFile':
        await copyFile(ask.source, ask.destination);
        return (await stat(ask.destination)).size;
      case 'chooseDevice':
        throw new Error('this tab streams from no device');
    }
  }

  setClipboard(text: string): void {
    void vscode.env.clipboard.writeText(text);
  }

  summary(summary: TabSummary): void {
    this.#summary = summary;
    const time = this.#times?.seen(summary, performance.now());
    if (time !== undefined) {
      this.#parent.output.channel.info(`[${this.title}] ${time}`);
    }
    this.panel.title = this.title;
    this.#parent.changed(this);
  }

  timings(text: string): void {
    this.#parent.output.channel.info(`[${this.title}] ${text}`);
    this.#parent.output.channel.show(true);
  }

  setting(section: string, text: string|null): void {
    if (!this.#parent.settings.keep(section, text, this)) {
      this.#parent.output.channel.warn(
          `[${this.title}] a setting was not kept: ${section}`);
    }
  }

  #programClosed(why: string): void {
    this.#relay.programClosed(why);
    if (this.#closed) {
      return;
    }
    this.#parent.output.channel.error(`[${this.title}] ${why}`);
    void vscode.window
        .showErrorMessage(
            `The engine of "${this.title}" stopped.`, 'Reopen', 'Show Log')
        .then((choice) => {
          if (choice === 'Reopen') {
            this.#parent.reopen(this);
          } else if (choice === 'Show Log') {
            this.#parent.output.channel.show();
          }
        });
  }

  #close(): void {
    this.#closed = true;
    this.#stopSettings();
    void this.#program.close();
    this.#parent.closed(this);
  }
}
