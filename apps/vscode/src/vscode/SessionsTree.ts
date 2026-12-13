// The sidebar's tree of the viewer tabs of this window, and their files. The
// active tab is selected when the tree is shown; a click shows a tab.

import * as vscode from 'vscode';

import {fileNodes, tabNode, type TreeNode} from '../core/TreeModel.js';

import type {TabRegistry} from './TabRegistry.js';
import type {ViewerTab} from './ViewerTab.js';

export const TREE_ID = 'ivlogcat.sessions';

function entryOf(tab: ViewerTab) {
  return {
    id: tab.id,
    title: tab.title,
    source: tab.source,
    latest: tab.latest,
    files: tab.files,
  };
}

export class SessionsTree implements vscode.TreeDataProvider<TreeNode>,
                                     vscode.Disposable {
  readonly view: vscode.TreeView<TreeNode>;
  readonly #registry: TabRegistry;
  readonly #changed = new vscode.EventEmitter<void>();
  readonly #subscriptions: vscode.Disposable[] = [];
  /** The nodes given last, by tab, so that a node can be revealed. */
  #tabNodes = new Map<number, TreeNode>();

  readonly onDidChangeTreeData = this.#changed.event;

  constructor(registry: TabRegistry) {
    this.#registry = registry;
    this.view = vscode.window.createTreeView(
        TREE_ID, {treeDataProvider: this, showCollapseAll: false});
    this.#subscriptions.push(
        this.view, this.#changed, registry.onDidChange(() => this.#refresh()),
        this.view.onDidChangeVisibility(() => this.#selectActive()));
  }

  getTreeItem(node: TreeNode): vscode.TreeItem {
    if (node.kind === 'tab') {
      const item = new vscode.TreeItem(
          node.label, vscode.TreeItemCollapsibleState.Expanded);
      item.id = `tab-${node.id}`;
      item.description = node.description;
      item.iconPath = new vscode.ThemeIcon(
          node.stream ? 'device-mobile' : 'output',
          node.recording ? new vscode.ThemeColor('charts.red') : undefined);
      item.contextValue = !node.stream ? 'tab.files' :
          node.recording               ? 'tab.stream.recording' :
                                         'tab.stream';
      item.command = {
        command: 'ivlogcat.revealTab',
        title: 'Show',
        arguments: [node],
      };
      return item;
    }
    const item =
        new vscode.TreeItem(node.label, vscode.TreeItemCollapsibleState.None);
    item.id = `file-${node.tabId}-${node.index}`;
    item.tooltip = node.path;
    item.resourceUri = vscode.Uri.file(node.path);
    item.iconPath = vscode.ThemeIcon.File;
    item.contextValue = node.capture ? 'file.capture' : 'file';
    item.command = {
      command: 'ivlogcat.revealTab',
      title: 'Show',
      arguments: [node],
    };
    return item;
  }

  getChildren(node?: TreeNode): TreeNode[] {
    if (node === undefined) {
      this.#tabNodes = new Map(this.#registry.tabs().map(
          (tab) => [tab.id, tabNode(entryOf(tab))]));
      return [...this.#tabNodes.values()];
    }
    if (node.kind === 'tab') {
      const tab = this.#registry.byId(node.id);
      return tab ? fileNodes(entryOf(tab)) : [];
    }
    return [];
  }

  getParent(node: TreeNode): TreeNode|undefined {
    return node.kind === 'file' ? this.#tabNodes.get(node.tabId) : undefined;
  }

  dispose(): void {
    for (const subscription of this.#subscriptions) {
      subscription.dispose();
    }
  }

  #refresh(): void {
    this.#changed.fire();
    // After VSCode has asked for the new nodes.
    setTimeout(() => this.#selectActive(), 0);
  }

  /** Selects the active tab, only while the tree is shown: never opens it. */
  #selectActive(): void {
    const active = this.#registry.active();
    const node = active && this.#tabNodes.get(active.id);
    if (this.view.visible && node) {
      void this.view.reveal(node, {select: true, focus: false, expand: true});
    }
  }
}
