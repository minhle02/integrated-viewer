// The extension: viewer tabs of log files and of devices' streams, and the
// sidebar that lists them.

import * as vscode from 'vscode';

import {registerCommands} from './vscode/Commands.js';
import {Output} from './vscode/Output.js';
import {
  LOG_FILE_EDITOR, LogFileEditor, ViewerSerializer,
} from './vscode/Restore.js';
import {SessionsTree} from './vscode/SessionsTree.js';
import {chooseDevice, RecordingItem} from './vscode/Streams.js';
import {TabRegistry} from './vscode/TabRegistry.js';
import {VIEW_TYPE} from './vscode/ViewerTab.js';

export function activate(context: vscode.ExtensionContext): void {
  const output = new Output();
  const registry = new TabRegistry(context, output);
  registry.answerWith(
      (_, ask) => ask.kind === 'chooseDevice' ? chooseDevice(ask.devices) :
                                                undefined);
  context.subscriptions.push(
      output, registry, new SessionsTree(registry), new RecordingItem(registry),
      ...registerCommands(registry),
      vscode.window.registerCustomEditorProvider(
          LOG_FILE_EDITOR, new LogFileEditor(registry), {
            webviewOptions: {retainContextWhenHidden: true},
            supportsMultipleEditorsPerDocument: true,
          }),
      vscode.window.registerWebviewPanelSerializer(
          VIEW_TYPE, new ViewerSerializer(registry)));
}

export function deactivate(): void {}
