// What the sidebar's tree shows: a node for each tab, with its files under it.

import {baseName} from './Labels.js';
import type {TabSummary} from './Protocol.js';
import type {TabSource} from './TabRelay.js';

/** What the tree needs of a tab. */
export interface TabEntry {
  id: number;
  title: string;
  source: TabSource;
  latest: TabSummary|undefined;
  files: string[];
}

export interface TabNode {
  kind: 'tab';
  id: number;
  label: string;
  description: string;
  stream: boolean;
  recording: boolean;
}

export interface FileNode {
  kind: 'file';
  tabId: number;
  index: number;
  label: string;
  path: string;
  /** The capture of a stream, which can be saved, not removed. */
  capture: boolean;
}

export type TreeNode = TabNode|FileNode;

function describe(entry: TabEntry): string {
  const summary = entry.latest;
  if (entry.source.kind === 'stream' || summary?.stream) {
    if (!summary?.stream) {
      return 'no device yet';
    }
    return summary.stream.running ? 'recording' : 'stopped';
  }
  switch (summary?.phase) {
    case 'loading':
      return 'loading';
    case 'failed':
      return 'failed';
    default:
      break;
  }
  const count = entry.files.length;
  return count === 1 ? '' : `${count} files`;
}

export function tabNode(entry: TabEntry): TabNode {
  const stream = entry.source.kind === 'stream' || !!entry.latest?.stream;
  return {
    kind: 'tab',
    id: entry.id,
    label: entry.title,
    description: describe(entry),
    stream,
    recording: !!entry.latest?.stream?.running,
  };
}

export function fileNodes(entry: TabEntry): FileNode[] {
  const capture = entry.source.kind === 'stream' || !!entry.latest?.stream;
  const nodes: FileNode[] = entry.files.map((path, index) => ({
    kind: 'file',
    tabId: entry.id,
    index,
    label: baseName(path),
    path,
    capture,
  }));
  // A stream that has no file yet: its index stays that of the tab's list.
  return nodes.filter((node) => node.path !== '');
}

/** The files left when one is taken out of a tab. */
export function without(files: string[], index: number): string[] {
  return files.filter((_, at) => at !== index);
}
