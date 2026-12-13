// The title of a tab, from what it shows.

import type {TabSummary} from './Protocol.js';
import type {TabSource} from './TabRelay.js';

/** The last part of a path, of either kind of slash. */
export function baseName(path: string): string {
  const parts = path.split(/[\\/]/).filter((part) => part !== '');
  return parts.at(-1) ?? path;
}

/** The files of a tab: what the page says, else those it was opened on. */
export function filesOf(source: TabSource, summary?: TabSummary): string[] {
  if (summary) {
    return summary.stream ? [summary.stream.file] : summary.files;
  }
  return source.kind === 'files' ? source.paths : [];
}

export function titleOf(source: TabSource, summary?: TabSummary): string {
  if (summary?.stream && summary.stream.serial !== '') {
    return summary.stream.serial;
  }
  if (source.kind === 'stream') {
    return 'Device';
  }
  const files = filesOf(source, summary);
  const first = files[0];
  if (first === undefined) {
    return 'Log Viewer';
  }
  return files.length === 1 ? baseName(first) :
                              `${baseName(first)} +${files.length - 1}`;
}
