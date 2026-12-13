// What the page tells the extension of what it shows, for the tree, the tab's
// title and the status bar.

import type {TabSummary} from '../../src/core/Protocol.js';

/** What a FilesSection of view.fbs gives. */
export interface FilesLike {
  openLength(): number;
  open(index: number): string|null;
  phase(): number;
  lineCount(): bigint|null;
}

/** What a StreamSection of view.fbs gives. */
export interface StreamLike {
  shown(): boolean;
  active(): boolean;
  serial(): string|null;
  file(): string|null;
  lineCount(): bigint;
}

const PHASES: TabSummary['phase'][] = ['closed', 'loading', 'loaded', 'failed'];

export function summaryOf(
    files: FilesLike|undefined, stream: StreamLike|undefined): TabSummary {
  const open: string[] = [];
  for (let i = 0; i < (files?.openLength() ?? 0); ++i) {
    open.push(files!.open(i) ?? '');
  }
  const summary: TabSummary = {
    files: open,
    phase: PHASES[files?.phase() ?? 0] ?? 'closed',
    lines: Number(files?.lineCount() ?? 0n),
  };
  if (stream && (stream.shown() || stream.active())) {
    summary.stream = {
      serial: stream.serial() ?? '',
      file: stream.file() ?? '',
      running: stream.active(),
    };
    summary.lines = Number(stream.lineCount());
  }
  return summary;
}

export function sameSummary(a: TabSummary|undefined, b: TabSummary): boolean {
  return a !== undefined && JSON.stringify(a) === JSON.stringify(b);
}
