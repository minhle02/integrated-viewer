// The commands of the extension: from the palette, the sidebar, the Explorer's
// menu, the row menu and keys.

import * as vscode from 'vscode';

import {folderFiles} from '../core/FolderFiles.js';
import type {Panel} from '../core/Protocol.js';
import {type TreeNode, without} from '../core/TreeModel.js';

import type {TabRegistry} from './TabRegistry.js';
import type {ViewerTab} from './ViewerTab.js';

/** What the page puts on a row for VSCode's menu. */
interface RowContext {
  panel: Panel;
  row: number;
}

/** Schemes of paths that the program, beside this extension host, can open. */
const LOCAL_SCHEMES = new Set(['file', 'vscode-remote']);

async function chooseFiles(): Promise<string[]> {
  const uris = await vscode.window.showOpenDialog(
      {canSelectMany: true, openLabel: 'Open', title: 'Open log files'});
  return (uris ?? []).map((uri) => uri.fsPath);
}

async function filesOfFolder(folder: vscode.Uri): Promise<string[]> {
  const entries = await vscode.workspace.fs.readDirectory(folder);
  return folderFiles(folder.fsPath, entries.map(([name, type]) => ({
    name,
    file: (type & vscode.FileType.File) !== 0,
  })));
}

/** The files of what the Explorer gave: files as they are, folders opened. */
async function expand(uris: readonly vscode.Uri[]): Promise<string[]> {
  const paths: string[] = [];
  for (const uri of uris) {
    if (!LOCAL_SCHEMES.has(uri.scheme)) {
      continue;
    }
    const stat = await vscode.workspace.fs.stat(uri);
    if ((stat.type & vscode.FileType.Directory) !== 0) {
      paths.push(...await filesOfFolder(uri));
    } else {
      paths.push(uri.fsPath);
    }
  }
  return paths;
}

export function registerCommands(registry: TabRegistry): vscode.Disposable[] {
  const tabOf = (node: TreeNode|undefined): ViewerTab|undefined => {
    if (node === undefined) {
      return registry.active();
    }
    return registry.byId(node.kind === 'tab' ? node.id : node.tabId);
  };
  const openPaths = (paths: string[], what: string) => {
    if (paths.length === 0) {
      void vscode.window.showInformationMessage(`No files in ${what}.`);
    } else {
      registry.open({kind: 'files', paths});
    }
  };
  const command = vscode.commands.registerCommand;

  return [
    command('ivlogcat.openFiles', async () => {
      const paths = await chooseFiles();
      if (paths.length > 0) {
        registry.open({kind: 'files', paths});
      }
    }),
    command('ivlogcat.openFolder', async () => {
      const [folder] = await vscode.window.showOpenDialog({
        canSelectFiles: false,
        canSelectFolders: true,
        openLabel: 'Open',
        title: 'Open the log files of a folder',
      }) ?? [];
      if (folder) {
        openPaths(await filesOfFolder(folder), folder.fsPath);
      }
    }),
    // The Explorer gives the item clicked, and all those selected.
    command(
        'ivlogcat.openInViewer',
        async (uri?: vscode.Uri, uris?: vscode.Uri[]) => {
          const chosen = uris && uris.length > 0 ? uris : uri ? [uri] : [];
          openPaths(await expand(chosen), 'what was chosen');
        }),
    command('ivlogcat.streamDevice', () => {
      registry.open({kind: 'stream'});
    }),
    command('ivlogcat.chooseDevice', (node?: TreeNode) => {
      const tab = tabOf(node);
      tab?.reveal();
      tab?.command({kind: 'chooseDevice'});
    }),
    command('ivlogcat.stopStream', (node?: TreeNode) => {
      tabOf(node)?.command({kind: 'streamStop'});
    }),
    command('ivlogcat.saveCapture', (node?: TreeNode) => {
      tabOf(node)?.command({kind: 'saveCapture'});
    }),
    command('ivlogcat.revealTab', (node?: TreeNode) => tabOf(node)?.reveal()),
    command('ivlogcat.closeTab', (node?: TreeNode) => {
      tabOf(node)?.panel.dispose();
    }),
    command('ivlogcat.addFiles', async (node?: TreeNode) => {
      const tab = tabOf(node);
      const more = tab ? await chooseFiles() : [];
      if (tab && more.length > 0) {
        tab.command(
            {kind: 'openPaths', paths: [...tab.files, ...more], arrange: true});
        tab.reveal();
      }
    }),
    command('ivlogcat.removeFile', (node?: TreeNode) => {
      const tab = tabOf(node);
      if (tab && node?.kind === 'file') {
        const rest = without(tab.files, node.index);
        tab.command(
            rest.length > 0 ? {kind: 'openPaths', paths: rest, arrange: false} :
                              {kind: 'closeFiles'});
      }
    }),
    command('ivlogcat.arrangeFiles', (node?: TreeNode) => {
      const tab = tabOf(node);
      tab?.command({kind: 'arrangeFiles'});
      tab?.reveal();
    }),
    command('ivlogcat.showTimings', () => {
      registry.active()?.command({kind: 'timings'});
    }),
    command('ivlogcat.focusSearch', () => {
      registry.active()?.command({kind: 'focusSearch'});
    }),
    // From the row menu, with what the page put on the row; from a key, with
    // nothing, and the page copies from the table that has the focus.
    command('ivlogcat.copy', (context?: Partial<RowContext>) => {
      registry.active()?.command({kind: 'copy', panel: context?.panel});
    }),
    command('ivlogcat.bookmarkRow', (context?: Partial<RowContext>) => {
      if (context?.panel !== undefined && context.row !== undefined) {
        const {panel, row} = context;
        registry.active()?.command({kind: 'bookmarkRow', panel, row});
      }
    }),
  ];
}
