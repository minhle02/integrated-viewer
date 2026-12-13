// How long a tab of files takes from its making to its first rows, and to the
// end of loading them, as the page's summaries tell it. Each is said once.

import type {TabSummary} from './Protocol.js';

export class OpenTimes {
  readonly #start: number;
  #rows = false;
  #loaded = false;

  /** A tab made at `start`, in milliseconds. */
  constructor(start: number) {
    this.#start = start;
  }

  /** A summary that came at `now`: what to write of it, if anything. */
  seen(summary: TabSummary, now: number): string|undefined {
    const ms = `${Math.round(now - this.#start)} ms`;
    if (!this.#loaded && summary.phase === 'loaded') {
      this.#loaded = true;
      const rows = this.#rows ? '' : 'first rows and ';
      this.#rows = true;
      return `opened: ${rows}${summary.lines} lines loaded after ${ms}`;
    }
    if (!this.#rows && summary.lines > 0) {
      this.#rows = true;
      return `opened: first rows after ${ms}`;
    }
    return undefined;
  }
}
