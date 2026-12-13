// Tabs that VSCode brings back: those it restores after a reload, and those it
// opens as a custom editor of a log file ("Open With…").

import * as vscode from 'vscode';

import type {TabRegistry} from './TabRegistry.js';

/** The custom editor's type, as package.json names it. */
export const LOG_FILE_EDITOR = 'ivlogcat.logFile';

/** What a tab's page keeps for a reload: the files it shows. */
interface Kept {
  paths?: unknown;
}

/** A tab of files comes back with them. One of a stream does not. */
export class ViewerSerializer implements vscode.WebviewPanelSerializer<Kept> {
  readonly #registry: TabRegistry;

  constructor(registry: TabRegistry) {
    this.#registry = registry;
  }

  async deserializeWebviewPanel(
      panel: vscode.WebviewPanel, state: Kept|undefined): Promise<void> {
    const paths = Array.isArray(state?.paths) ?
        state.paths.filter((path): path is string => typeof path === 'string') :
        [];
    if (paths.length === 0) {
      panel.dispose();
      return;
    }
    this.#registry.adopt(panel, {kind: 'files', paths});
  }
}

/** A log file opened with "Open With… Log Viewer". It is only read. */
export class LogFileEditor implements
    vscode.CustomReadonlyEditorProvider<vscode.CustomDocument> {
  readonly #registry: TabRegistry;

  constructor(registry: TabRegistry) {
    this.#registry = registry;
  }

  openCustomDocument(uri: vscode.Uri): vscode.CustomDocument {
    return {uri, dispose: () => {}};
  }

  resolveCustomEditor(
      document: vscode.CustomDocument, panel: vscode.WebviewPanel): void {
    this.#registry.adopt(panel, {kind: 'files', paths: [document.uri.fsPath]});
  }
}
