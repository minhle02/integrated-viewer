// What a tab shows: a toolbar, the log and a status line. Each part draws the
// newest section it reads, once per task however many came.

import {type Intent, type Section, view, type Viewer} from 'ivlogcat/web';

import type {TabCommand, TabSummary} from '../src/core/Protocol.js';

import {sameSummary, summaryOf} from './core/Summary.js';
import {Timings} from './core/Timings.js';
import {button, count, el} from './Dom.js';
import {RowTable} from './RowTable.js';

/** What the screens need of the page around them. */
export interface ScreensHost {
  summary(summary: TabSummary): void;
  timings(text: string): void;
}

/** The newest of each section. */
interface Latest {
  files?: view.FilesSection;
  log?: view.LogSection;
  stream?: view.StreamSection;
}

const EMPTINESS: Partial<Record<view.Emptiness, string>> = {
  [view.Emptiness.NothingOpen]: 'No files open',
  [view.Emptiness.NothingCaptured]: 'Nothing was captured',
  [view.Emptiness.FilteredOut]: 'No lines pass the filters',
  [view.Emptiness.OpeningDevice]: 'Opening the device\'s log…',
  [view.Emptiness.WaitingFirstLine]: 'Waiting for the first line…',
  [view.Emptiness.NotYet]: 'No lines to show yet',
};

export class Screens {
  readonly #viewer: Viewer;
  readonly #host: ScreensHost;
  readonly #timings = new Timings();
  readonly #log: RowTable;
  readonly #status: HTMLElement;
  readonly #latest: Latest = {};
  #drawQueued = false;
  #summary: TabSummary|undefined;

  constructor(root: HTMLElement, viewer: Viewer, host: ScreensHost) {
    this.#viewer = viewer;
    this.#host = host;
    const send = (intent: Intent) => this.#viewer.send(intent);
    this.#log = new RowTable({
      panel: view.PanelId.Log,
      label: 'Log',
      send,
      onInput: (at) => this.#timings.input(at),
    });
    const toolbar = el(
        'div', 'toolbar',
        button(
            {icon: 'new-file', text: 'Open', title: 'Open Files…',
             className: 'button primary'},
            () => send(new view.FilesBrowseT())));
    this.#status = el('div', 'status');
    root.append(el('div', 'screen', toolbar, this.#log.element, this.#status));
  }

  state(section: Section): void {
    if (section instanceof view.FilesSection) {
      this.#latest.files = section;
    } else if (section instanceof view.LogSection) {
      this.#latest.log = section;
    } else if (section instanceof view.StreamSection) {
      this.#latest.stream = section;
    }
    if (!this.#drawQueued) {
      this.#drawQueued = true;
      queueMicrotask(() => this.#draw());
    }
  }

  command(command: TabCommand): void {
    if (command.kind === 'timings') {
      this.#host.timings(this.#timings.report());
    }
  }

  #draw(): void {
    this.#drawQueued = false;
    const {files, log, stream} = this.#latest;
    const emptiness = log?.emptiness() ?? view.Emptiness.NotYet;
    this.#log.setEmpty(
        emptiness === view.Emptiness.None ? undefined : EMPTINESS[emptiness],
        emptiness === view.Emptiness.NothingOpen ?
            button(
                {text: 'Open files', title: 'Open Files…',
                 className: 'button primary'},
                () => this.#viewer.send(new view.FilesBrowseT())) :
            undefined);
    this.#log.render(log?.rows() ?? null);
    this.#drawStatus();
    this.#timings.drawn(performance.now());

    const summary = summaryOf(files, stream);
    if (!sameSummary(this.#summary, summary)) {
      this.#summary = summary;
      this.#host.summary(summary);
    }
  }

  #drawStatus(): void {
    const {files, log} = this.#latest;
    const items: string[] = [];
    const open = files?.openLength() ?? 0;
    if (open === 0) {
      items.push('No files open');
    } else {
      items.push(`${count(open)} ${open === 1 ? 'file' : 'files'}`);
      const lines = files?.lineCount() ?? null;
      if (lines !== null) {
        items.push(`${count(lines)} lines`);
      }
      items.push(`${count(log?.rows()?.rowCount() ?? 0n)} shown`);
      const done = files?.loadDone() ?? null;
      if (files?.phase() === view.FilesPhaseKind.Loading && done !== null) {
        items.push(`Loading, ${Math.floor(done * 100)}%`);
      }
    }
    this.#status.replaceChildren(...items.map((text) => el('span', '', text)));
  }
}
