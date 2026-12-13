// The extension: viewer tabs of log files and of devices' streams.

import * as vscode from 'vscode';

import {Output} from './vscode/Output.js';
import {TabRegistry} from './vscode/TabRegistry.js';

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
      }));
}

export function deactivate(): void {}
