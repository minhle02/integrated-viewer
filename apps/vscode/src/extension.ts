// The extension: viewer tabs of log files and of devices' streams.

import * as vscode from 'vscode';

import type {Panel} from './core/Protocol.js';
import {Output} from './vscode/Output.js';
import {TabRegistry} from './vscode/TabRegistry.js';

/** What the page puts on a row for VSCode's menu. */
interface RowContext {
  panel: Panel;
  row: number;
}

async function chooseFiles(): Promise<string[]> {
  const uris = await vscode.window.showOpenDialog(
      {canSelectMany: true, openLabel: 'Open', title: 'Open log files'});
  return (uris ?? []).map((uri) => uri.fsPath);
}

export function activate(context: vscode.ExtensionContext): void {
  const output = new Output();
  const registry = new TabRegistry(context, output);
  context.subscriptions.push(
      output, registry,
      vscode.commands.registerCommand('ivlogcat.openFiles', async () => {
        const paths = await chooseFiles();
        if (paths.length > 0) {
          registry.open({kind: 'files', paths});
        }
      }),
      vscode.commands.registerCommand('ivlogcat.showTimings', () => {
        registry.active()?.command({kind: 'timings'});
      }),
      vscode.commands.registerCommand('ivlogcat.focusSearch', () => {
        registry.active()?.command({kind: 'focusSearch'});
      }),
      // From the row menu, with what the page put on the row; from a key, with
      // nothing, and the page copies from the table that has the focus.
      vscode.commands.registerCommand(
          'ivlogcat.copy', (context?: Partial<RowContext>) => {
            registry.active()?.command({kind: 'copy', panel: context?.panel});
          }),
      vscode.commands.registerCommand(
          'ivlogcat.bookmarkRow', (context?: Partial<RowContext>) => {
            if (context?.panel !== undefined && context.row !== undefined) {
              const {panel, row} = context;
              registry.active()?.command({kind: 'bookmarkRow', panel, row});
            }
          }));
}

export function deactivate(): void {}
