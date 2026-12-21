// The viewer tabs of this window, and which one is active.

import {existsSync} from 'node:fs';
import {availableParallelism} from 'node:os';

import * as vscode from 'vscode';

import type {Ask} from '../core/Protocol.js';
import type {TabSource} from '../core/TabRelay.js';
import {Settings} from '../core/Settings.js';
import {threadsFor} from '../core/Threads.js';

import type {Output} from './Output.js';
import {
  panelOptions, type TabParent, VIEW_TYPE, ViewerTab,
} from './ViewerTab.js';

/** Set while a viewer tab is the active editor, for keys and menus. */
export const FOCUSED_KEY = 'ivlogcat.viewerFocused';

/** The program: IV_ENGINE_PROGRAM, when developing, else the packaged one. */
export function enginePath(extension: vscode.Uri): string {
  const named = process.env['IV_ENGINE_PROGRAM'];
  if (named) {
    return named;
  }
  const name = process.platform === 'win32' ? 'iv_logcat_host.exe' : 'iv_logcat_host';
  return vscode.Uri.joinPath(extension, 'bin', name).fsPath;
}

export class TabRegistry implements TabParent, vscode.Disposable {
  readonly extensionUri: vscode.Uri;
  readonly output: Output;
  readonly settings: Settings;
  readonly #storage: vscode.Uri;
  readonly #tabs = new Map<number, ViewerTab>();
  readonly #changed = new vscode.EventEmitter<ViewerTab|undefined>();
  #active: ViewerTab|undefined;
  /** Asks that someone other than the tab answers. */
  #answerer: ((tab: ViewerTab, ask: Ask) => Promise<unknown>|undefined)|
      undefined;

  /** A tab was added, changed, activated or closed. */
  readonly onDidChange = this.#changed.event;

  constructor(context: vscode.ExtensionContext, output: Output) {
    this.extensionUri = context.extensionUri;
    this.#storage = context.globalStorageUri;
    this.output = output;
    this.settings = new Settings(context.globalState);
  }

  /** Opens a tab in the active editor group, or none if there is no program. */
  open(source: TabSource): ViewerTab|undefined {
    if (!this.#hasEngine()) {
      return undefined;
    }
    const panel = vscode.window.createWebviewPanel(
        VIEW_TYPE, 'Log Viewer', vscode.ViewColumn.Active,
        panelOptions(this.extensionUri));
    return this.adopt(panel, source);
  }

  /** Takes a panel that VSCode made: restored, or of a custom editor. */
  adopt(panel: vscode.WebviewPanel, source: TabSource): ViewerTab|undefined {
    if (!this.#hasEngine()) {
      panel.webview.html = '<!DOCTYPE html><p>The engine is not there.</p>';
      return undefined;
    }
    const tab = new ViewerTab(this, panel, source);
    this.#tabs.set(tab.id, tab);
    if (panel.active) {
      this.activated(tab, true);
    }
    this.#changed.fire(tab);
    return tab;
  }

  tabs(): ViewerTab[] {
    return [...this.#tabs.values()];
  }

  active(): ViewerTab|undefined {
    return this.#active;
  }

  byId(id: number): ViewerTab|undefined {
    return this.#tabs.get(id);
  }

  /** The asks that the tab leaves to someone else, such as for a device. */
  answerWith(answerer: (tab: ViewerTab, ask: Ask) => Promise<unknown>|
             undefined): void {
    this.#answerer = answerer;
  }

  // TabParent.

  programFor(source: TabSource):
      {program: string; threads: number; captureFolder?: string} {
    const threads =
        vscode.workspace.getConfiguration('ivlogcat').get('threads');
    const captures = vscode.Uri.joinPath(this.#storage, 'captures').fsPath;
    return {
      program: enginePath(this.extensionUri),
      threads: threadsFor(threads, availableParallelism()),
      ...(source.kind === 'stream' ? {captureFolder: captures} : {}),
    };
  }

  answer(tab: ViewerTab, ask: Ask): Promise<unknown>|undefined {
    return this.#answerer?.(tab, ask);
  }

  changed(tab: ViewerTab): void {
    this.#changed.fire(tab);
  }

  activated(tab: ViewerTab, active: boolean): void {
    if (active) {
      this.#active = tab;
    } else if (this.#active === tab) {
      this.#active = undefined;
    }
    void vscode.commands.executeCommand(
        'setContext', FOCUSED_KEY, this.#active !== undefined);
    this.#changed.fire(tab);
  }

  closed(tab: ViewerTab): void {
    this.#tabs.delete(tab.id);
    if (this.#active === tab) {
      this.activated(tab, false);
    }
    this.#changed.fire(undefined);
  }

  /** A tab whose program stopped: a new one on the same files, in its place. */
  reopen(tab: ViewerTab): void {
    const source: TabSource = tab.source.kind === 'files' ?
        {kind: 'files', paths: tab.files} :
        tab.source;
    tab.panel.dispose();
    this.open(source);
  }

  dispose(): void {
    for (const tab of this.tabs()) {
      tab.panel.dispose();
    }
    this.#changed.dispose();
  }

  #hasEngine(): boolean {
    const program = enginePath(this.extensionUri);
    if (existsSync(program)) {
      return true;
    }
    void vscode.window.showErrorMessage(
        `The engine is not at ${program}. Build it, and set ` +
        'IV_ENGINE_PROGRAM.');
    return false;
  }
}
