// What a tab shows: the toolbar, the log and the pane beside it, the search
// results and the selected line under them, and the status line. Each part
// draws the newest sections, once per task however many came.

import {type Intent, type Section, view, type Viewer} from 'ivlogcat/web';

import type {Ask, Panel, TabCommand, TabSummary} from '../src/core/Protocol.js';

import {asDeviceAnswer, devicesOf, mayAsk} from './core/Devices.js';
import {rowMenuItems} from './core/RowMenuItems.js';
import {sameSummary, summaryOf} from './core/Summary.js';
import {Timings} from './core/Timings.js';
import {UserColors} from './core/UserColors.js';
import {button, el} from './Dom.js';
import {ArrangeDialog, CacheCheckDialog} from './FileDialogs.js';
import {searchEmpty, searchNote, statusItems} from './core/Status.js';
import {ContextMenu} from './ContextMenu.js';
import {DetailPane, drawStatus} from './Panels.js';
import {RowTable} from './RowTable.js';
import {SidePane} from './SidePane.js';
import {StreamControls} from './StreamControls.js';
import {Toolbar} from './Toolbar.js';

/** What the screens need of the page around them. */
export interface ScreensHost {
  summary(summary: TabSummary): void;
  timings(text: string): void;
  /** Asks the extension, and settles with its answer. */
  ask(ask: Ask): Promise<unknown>;
}

/** The newest of each section. */
interface Latest {
  files?: view.FilesSection;
  filters?: view.FiltersSection;
  log?: view.LogSection;
  search?: view.SearchSection;
  stream?: view.StreamSection;
  bookmarks?: view.BookmarksSection;
  notices?: view.NoticesSection;
  /** Sent once: the colors of filters. */
  userColors?: UserColors;
}

const EMPTINESS: Partial<Record<view.Emptiness, string>> = {
  [view.Emptiness.NothingOpen]: 'No files open',
  [view.Emptiness.NothingCaptured]: 'Nothing was captured',
  [view.Emptiness.FilteredOut]: 'No lines pass the filters',
  [view.Emptiness.OpeningDevice]: 'Opening the device\'s log…',
  [view.Emptiness.WaitingFirstLine]: 'Waiting for the first line…',
  [view.Emptiness.NotYet]: 'No lines to show yet',
};

/** The lowest the results may be, and the least the log keeps. */
/** The key that copies, as the menu shows it. */
const COPY_KEY = navigator.platform.startsWith('Mac') ? '⌘C' : 'Ctrl+C';
const LOWEST_BOTTOM = 96;
const LOWEST_LOG = 120;

export class Screens {
  readonly toolbar: Toolbar;
  readonly #viewer: Viewer;
  readonly #host: ScreensHost;
  readonly #streams: boolean;
  readonly #timings = new Timings();
  readonly #screen: HTMLElement;
  readonly #log: RowTable;
  readonly #menu: ContextMenu;
  readonly #results: RowTable;
  readonly #resultsNote: HTMLElement;
  readonly #resultsMeter: HTMLElement;
  readonly #resultsClear: HTMLButtonElement;
  readonly #refusal: HTMLElement;
  readonly #pane: SidePane;
  readonly #detail = new DetailPane();
  readonly #status: HTMLElement;
  readonly #arrange: ArrangeDialog;
  readonly #check: CacheCheckDialog;
  readonly #streamControls: StreamControls|undefined;
  readonly #latest: Latest = {};
  #drawQueued = false;
  #paneShown = true;
  #focused: Panel = view.PanelId.Log;
  #summary: TabSummary|undefined;
  /** Whether to ask for a device once the devices are known. */
  #askForDevice: boolean;
  #asking = false;

  constructor(
      root: HTMLElement, viewer: Viewer, host: ScreensHost, streams: boolean) {
    this.#viewer = viewer;
    this.#host = host;
    this.#streams = streams;
    const send = (intent: Intent) => this.#viewer.send(intent);
    const onInput = (at: number) => this.#timings.input(at);

    this.toolbar = new Toolbar({send, togglePane: () => this.#togglePane()});
    this.#askForDevice = streams;
    if (streams) {
      this.#streamControls =
          new StreamControls(send, () => void this.#chooseDevice());
      this.toolbar.source.append(this.#streamControls.element);
    } else {
      this.toolbar.source.append(button(
          {icon: 'new-file', text: 'Open', title: 'Open Files…',
           className: 'button primary'},
          () => send(new view.FilesBrowseT())));
    }

    const onRowMenu = (panel: Panel) => (row: bigint, event: MouseEvent) =>
        this.#rowMenu(panel, row, event);
    this.#log = new RowTable({
      panel: view.PanelId.Log,
      label: 'Log',
      send,
      onInput,
      onRowMenu: onRowMenu(view.PanelId.Log),
    });
    this.#results = new RowTable({
      panel: view.PanelId.Search,
      label: 'Search results',
      send,
      onInput,
      onRowMenu: onRowMenu(view.PanelId.Search),
    });
    this.#pane = new SidePane(root, send);
    this.#menu = new ContextMenu(root);

    this.#resultsNote = el('span', 'note');
    const fill = el('span');
    this.#resultsMeter = el('span', 'meter', fill);
    this.#resultsClear = button(
        {icon: 'close', title: 'Clear the search', className: 'icon'},
        () => send(new view.SearchClearT()));
    this.#refusal = el('p', 'error refusal');
    const results = el(
        'div', 'results',
        el('div', 'caption', el('span', '', 'SEARCH RESULTS'),
           this.#resultsNote, this.#resultsMeter, el('span', 'grow'),
           this.#resultsClear),
        this.#refusal, this.#results.element);

    const splitter = el('div', 'splitter');
    splitter.title = 'Drag to resize';
    this.#status = el('div', 'status');
    this.#screen = el(
        'div', 'screen', this.toolbar.element,
        el('div', 'middle', this.#log.element, this.#pane.element), splitter,
        el('div', 'bottom', results, this.#detail.element), this.#status);
    root.append(this.#screen);
    this.#arrange = new ArrangeDialog(root, send);
    this.#check = new CacheCheckDialog(root);
    this.#dragToResize(splitter);

    const tables = [
      [view.PanelId.Log, this.#log],
      [view.PanelId.Search, this.#results],
    ] as const;
    for (const [panel, table] of tables) {
      table.element.addEventListener('focusin', () => {
        this.#focused = panel;
      });
    }
    document.addEventListener('copy', (event) => this.#onCopy(event));
  }

  state(section: Section): void {
    const latest = this.#latest;
    if (section instanceof view.FilesSection) {
      latest.files = section;
    } else if (section instanceof view.FiltersSection) {
      latest.filters = section;
    } else if (section instanceof view.LogSection) {
      latest.log = section;
    } else if (section instanceof view.SearchSection) {
      latest.search = section;
    } else if (section instanceof view.StreamSection) {
      latest.stream = section;
    } else if (section instanceof view.BookmarksSection) {
      latest.bookmarks = section;
    } else if (section instanceof view.NoticesSection) {
      latest.notices = section;
    } else if (section instanceof view.UserColorsSection) {
      latest.userColors = UserColors.from(section);
      this.#log.colors = latest.userColors;
      this.#results.colors = latest.userColors;
    }
    if (!this.#drawQueued) {
      this.#drawQueued = true;
      queueMicrotask(() => this.#draw());
    }
  }

  /** The newest sections, for parts that the screens do not draw. */
  get latest(): Readonly<Latest> {
    return this.#latest;
  }

  command(command: TabCommand): void {
    switch (command.kind) {
      case 'focusSearch':
        this.toolbar.focusSearch();
        break;
      case 'timings':
        this.#host.timings(this.#timings.report());
        break;
      case 'chooseDevice':
        void this.#chooseDevice();
        break;
      default:
        break;
    }
  }

  #draw(): void {
    this.#drawQueued = false;
    const {files, filters, log, search, stream, bookmarks, notices} =
        this.#latest;

    this.toolbar.render(filters, search, log, this.#paneShown);
    this.#streamControls?.render(stream, log?.rows()?.following() ?? false);
    if (this.#askForDevice && mayAsk(stream)) {
      this.#askForDevice = false;
      void this.#chooseDevice();
    }

    const emptiness = log?.emptiness() ?? view.Emptiness.NotYet;
    this.#log.setEmpty(
        emptiness === view.Emptiness.None ? undefined : EMPTINESS[emptiness],
        emptiness === view.Emptiness.NothingOpen && !this.#streams ?
            button(
                {text: 'Open files', title: 'Open Files…',
                 className: 'button primary'},
                () => this.#viewer.send(new view.FilesBrowseT())) :
            undefined);
    this.#log.render(log?.rows() ?? null);

    this.#results.setEmpty(searchEmpty(search));
    this.#results.render(search?.rows() ?? null);
    this.#resultsNote.textContent = searchNote(search);
    const running = search?.phase() === view.SearchPhaseKind.Running &&
        search.rowsCovered() > 0n;
    this.#resultsMeter.hidden = !running;
    if (running) {
      const done = Number(search.rowsSearched()) / Number(search.rowsCovered());
      (this.#resultsMeter.firstElementChild as HTMLElement).style.width =
          `${Math.round(done * 100)}%`;
    }
    this.#resultsClear.hidden =
        (search?.phase() ?? view.SearchPhaseKind.Idle) ===
        view.SearchPhaseKind.Idle;
    const refusal = search?.refusal() ?? null;
    this.#refusal.hidden = refusal === null;
    this.#refusal.textContent =
        refusal === null ? '' : `Not searched: ${refusal}`;

    this.#pane.render(filters, bookmarks, this.#latest.userColors);
    this.#detail.render(log?.detail() ?? null);
    drawStatus(this.#status, statusItems(
        {files, log, stream, notices, streams: this.#streams}));
    this.#arrange.render(files);
    this.#check.render(files);
    this.#timings.drawn(performance.now());

    const summary = summaryOf(files, stream);
    if (!sameSummary(this.#summary, summary)) {
      this.#summary = summary;
      this.#host.summary(summary);
    }
  }

  /** VSCode's quick pick of the devices, and the stream started on one. */
  async #chooseDevice(): Promise<void> {
    if (this.#asking) {
      return;
    }
    this.#asking = true;
    try {
      const devices = devicesOf(this.#latest.stream);
      const answer = asDeviceAnswer(
          await this.#host.ask({kind: 'chooseDevice', devices}));
      if (answer && 'retry' in answer) {
        // Asked again once the devices are known again.
        this.#askForDevice = true;
        this.#viewer.send(new view.DevicesRetryT());
      } else if (answer) {
        this.#viewer.send(new view.DeviceChooseT(answer.serial));
        this.#viewer.send(new view.StreamStartT());
      }
    } finally {
      this.#asking = false;
    }
  }

  #togglePane(): void {
    this.#paneShown = !this.#paneShown;
    this.#pane.element.hidden = !this.#paneShown;
    this.#screen.classList.toggle('no-pane', !this.#paneShown);
    this.#draw();
  }

  /**
   * The row's menu: the app was told of the right-click, and the state came
   * back in the same call, so what the menu offers is known.
   */
  #rowMenu(panel: Panel, row: bigint, event: MouseEvent): void {
    const section =
        panel === view.PanelId.Log ? this.#latest.log : this.#latest.search;
    const items = rowMenuItems(
        section?.rows()?.menu() ?? null, this.#latest.bookmarks?.most() ?? 0,
        COPY_KEY);
    this.#menu.open(event.clientX, event.clientY, items, (item) => {
      if (item.action === 'copy' && item.copy) {
        this.#viewer.send(new view.CopySelectionT(
            panel, item.copy.field, item.copy.filter));
      } else if (item.action === 'bookmark') {
        this.#viewer.send(new view.BookmarkRowT(panel, row));
      }
    });
  }

  #onCopy(event: ClipboardEvent): void {
    const inTable = document.activeElement instanceof HTMLElement &&
        document.activeElement.closest('.table') !== null;
    if (inTable) {
      event.preventDefault();
      this.#viewer.send(new view.CopySelectionT(this.#focused));
    }
  }

  #dragToResize(splitter: HTMLElement): void {
    let from: {y: number; height: number}|undefined;
    const bottom = () => this.#screen.querySelector('.bottom') as HTMLElement;
    splitter.addEventListener('pointerdown', (event) => {
      const height = bottom().getBoundingClientRect().height;
      from = {y: event.clientY, height};
      splitter.setPointerCapture(event.pointerId);
    });
    splitter.addEventListener('pointermove', (event) => {
      if (!from) {
        return;
      }
      const room = this.#screen.getBoundingClientRect().height;
      const wanted = from.height + from.y - event.clientY;
      const height =
          Math.max(LOWEST_BOTTOM, Math.min(room - LOWEST_LOG - 120, wanted));
      this.#screen.style.setProperty('--bottom', `${height}px`);
    });
    splitter.addEventListener('pointerup', () => {
      from = undefined;
    });
  }
}
