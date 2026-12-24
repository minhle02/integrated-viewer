// A table of log rows: the log, or the search results. It draws the rows the
// app holds where the app says the view is, and turns input into intents.
// Which rows are in view, what is selected and where the thumb is are the
// app's: nothing here works them out.

import {type Intent, view} from 'ivlogcat/web';

import {cellParts} from './core/CellText.js';
import {dragged, template} from './core/ColumnWidths.js';
import {dragRows, outside} from './core/DragScroll.js';
import {rowSlots} from './core/RowSlots.js';
import {isSelected} from './core/Selected.js';
import {refOf, type UserColors} from './core/UserColors.js';
import {count} from './core/Words.js';
import {applyLook, el} from './Dom.js';

/** The fewest pixels of a thumb, as the desktop app has. */
const MINIMUM_THUMB = 20;
/** Whether ⌘ does what Ctrl does elsewhere. */
const IS_MAC = navigator.platform.startsWith('Mac');

interface Column {
  title: string;
  /** Dim unless a filter's look colors the row. */
  secondary: boolean;
  right: boolean;
  cell: (row: view.Row) => view.Cell|null;
}

const COLUMNS: Column[] = [
  {title: 'Line', secondary: true, right: true, cell: () => null},
  {title: 'Time', secondary: true, right: false, cell: (row) => row.time()},
  {title: 'PID', secondary: true, right: true, cell: (row) => row.pid()},
  {title: 'TID', secondary: true, right: true, cell: (row) => row.tid()},
  {title: '', secondary: false, right: false, cell: (row) => row.level()},
  {title: 'Tag', secondary: false, right: false, cell: (row) => row.tag()},
  {title: 'Message', secondary: false, right: false,
   cell: (row) => row.message()},
];

export interface RowTableOptions {
  panel: view.PanelId;
  label: string;
  send: (intent: Intent) => void;
  /** A key or wheel input, at the time of its event. */
  onInput?: (at: number) => void;
  /** A row was right-clicked, after the app was told. */
  onRowMenu?: (row: bigint, event: MouseEvent) => void;
}

function fill(cell: HTMLElement, source: view.Cell|null): void {
  cell.replaceChildren(...cellParts(source).map(
      (part) => part.marked ? el('mark', '', part.text) :
                              document.createTextNode(part.text)));
}

export class RowTable {
  readonly element: HTMLElement;
  readonly #options: RowTableOptions;
  readonly #body: HTMLElement;
  readonly #track: HTMLElement;
  readonly #thumb: HTMLElement;
  readonly #empty: HTMLElement;
  readonly #pool: HTMLElement[] = [];
  #rows: view.RowsView|null = null;
  #rowHeight = 0;
  #fit = 0;
  #trackLength = 0;
  #wheel = 0;
  #wheelQueued = false;
  #pressed: bigint|undefined;
  /** The column titles, whose widths a drag starts from. */
  readonly #titles: HTMLElement[];
  /** The fixed columns' widths in pixels, once one was dragged. */
  #widths: number[]|undefined;
  /** While a drag is out of the rows: where the pointer is, and since when. */
  #dragY: number|undefined;
  #dragFrameAt: number|undefined;
  #thumbGrab: number|undefined;

  constructor(options: RowTableOptions) {
    this.#options = options;
    this.#titles = COLUMNS.map((column, index) => {
      const title = el('span', `title${column.right ? ' right' : ''}`,
                       el('span', 'label', column.title));
      // All but the message, which takes the rest, are dragged by an edge.
      if (index < COLUMNS.length - 1) {
        title.append(this.#grip(index));
      }
      return title;
    });
    const head = el('div', 'head', ...this.#titles);
    this.#body = el('div', 'body');
    this.#thumb = el('div', 'thumb');
    this.#track = el('div', 'track', this.#thumb);
    this.#empty = el('div', 'empty');
    this.#empty.hidden = true;
    this.element =
        el('div', 'table', head, this.#body, this.#track, this.#empty);
    this.element.tabIndex = 0;
    this.element.setAttribute('role', 'grid');
    this.element.setAttribute('aria-label', options.label);

    new ResizeObserver(() => this.#layout()).observe(this.#body);
    this.#body.addEventListener(
        'wheel', (e) => this.#onWheel(e), {passive: false});
    this.element.addEventListener('keydown', (e) => this.#onKey(e));
    this.#body.addEventListener('pointerdown', (e) => this.#onPress(e));
    this.#body.addEventListener('pointermove', (e) => this.#onDrag(e));
    const release = () => {
      this.#pressed = undefined;
      this.#dragY = undefined;
    };
    this.#body.addEventListener('pointerup', release);
    this.#body.addEventListener('pointercancel', release);
    this.#body.addEventListener('contextmenu', (e) => this.#onMenu(e));
    this.#track.addEventListener('pointerdown', (e) => this.#onThumbPress(e));
    this.#track.addEventListener('pointermove', (e) => this.#onThumbDrag(e));
    this.#track.addEventListener('pointerup', (e) => this.#onThumbRelease(e));
  }

  /** The user colors, from the app, that the looks of rows are drawn in. */
  colors: UserColors|undefined;

  /** Words in place of the rows, or none to show the rows. */
  setEmpty(text: string|undefined, action?: HTMLElement): void {
    this.#empty.hidden = text === undefined;
    this.#empty.replaceChildren(
        ...(text === undefined ? [] : [el('p', '', text)]),
        ...(action ? [action] : []));
  }

  render(rows: view.RowsView|null): void {
    this.#rows = rows;
    if (this.#rowHeight === 0) {
      this.#layout();
    }
    const height = this.#rowHeight || 1;
    const slots = rows ? rowSlots(rows, this.#pool.length) : [];
    const offset = rows?.topOffset() ?? 0;
    const selection = rows?.selection() ?? null;
    for (const [index, element] of this.#pool.entries()) {
      const slot = slots[index];
      element.hidden = slot === undefined;
      if (slot === undefined) {
        continue;
      }
      element.style.transform = `translateY(${(index - offset) * height}px)`;
      const row = slot.held === undefined ? null : rows!.rows(slot.held);
      const selected = isSelected(selection, slot.row);
      this.#fillRow(element, row, selected);
    }
    const thumb = rows?.thumb() ?? null;
    this.#thumb.hidden = thumb === null;
    if (thumb) {
      this.#thumb.style.transform = `translateY(${thumb.top()}px)`;
      this.#thumb.style.height = `${thumb.height()}px`;
    }
  }

  focus(): void {
    this.element.focus();
  }

  #fillRow(element: HTMLElement, row: view.Row|null, selected: boolean): void {
    const mark = row?.mark() ?? null;
    element.className = [
      'row',
      row === null ? 'placeholder' : '',
      mark !== null ? `marked m${mark}` : '',
      row?.dim() ? 'dim' : '',
      row?.faint() ? 'faint' : '',
      selected ? 'selected' : '',
    ].join(' ');
    // A filter's look takes every column, in place of the level's mark.
    applyLook(element, row === null ?
        null :
        this.colors?.look(refOf(row.userColor()), row.style()) ?? null);
    const cells = element.children;
    for (const [index, column] of COLUMNS.entries()) {
      const cell = cells[index] as HTMLElement;
      if (row === null) {
        cell.replaceChildren();
      } else if (index === 0) {
        cell.textContent = count(row.line());
      } else {
        fill(cell, column.cell(row));
      }
    }
  }

  /** The edge after a column's title, which resizes it when dragged. */
  #grip(column: number): HTMLElement {
    const grip = el('span', 'grip');
    grip.title = 'Drag to resize';
    let from: {x: number; width: number}|undefined;
    grip.addEventListener('pointerdown', (event) => {
      if (event.button !== 0) {
        return;
      }
      event.preventDefault();
      event.stopPropagation();
      this.#widths ??= this.#titles.slice(0, -1).map(
          (title) => title.getBoundingClientRect().width);
      from = {x: event.clientX, width: this.#widths[column]!};
      grip.setPointerCapture(event.pointerId);
      grip.classList.add('active');
    });
    grip.addEventListener('pointermove', (event) => {
      if (from && this.#widths) {
        this.#widths[column] = dragged(from.width, event.clientX - from.x);
        this.element.style.setProperty('--columns', template(this.#widths));
      }
    });
    const release = () => {
      from = undefined;
      grip.classList.remove('active');
    };
    grip.addEventListener('pointerup', release);
    grip.addEventListener('pointercancel', release);
    return grip;
  }

  #layout(): void {
    if (this.#rowHeight === 0) {
      const probe = this.#newRow();
      probe.style.visibility = 'hidden';
      (probe.lastElementChild as HTMLElement).textContent = 'Mg';
      this.#body.append(probe);
      this.#rowHeight = Math.round(probe.getBoundingClientRect().height);
      probe.remove();
      this.element.style.setProperty('--row-height', `${this.#rowHeight}px`);
    }
    if (this.#rowHeight === 0) {
      return;  // not shown yet
    }
    const fit = this.#body.clientHeight / this.#rowHeight;
    while (this.#pool.length < Math.ceil(fit) + 1) {
      const row = this.#newRow();
      row.hidden = true;
      this.#pool.push(row);
      this.#body.append(row);
    }
    const track = this.#track.clientHeight;
    if (fit !== this.#fit || track !== this.#trackLength) {
      this.#fit = fit;
      this.#trackLength = track;
      this.#options.send(new view.TableResizedT(
          this.#options.panel, fit, new view.TrackT(track, MINIMUM_THUMB)));
    }
  }

  #newRow(): HTMLElement {
    return el('div', 'row', ...COLUMNS.map((column) => el(
        'span', `${column.secondary ? 'secondary' : 'primary'}${
            column.right ? ' right' : ''}`)));
  }

  /**
   * The row under a point of the body, or none past the last. With `clamp`, a
   * point above or below the rows is taken as the first or last row shown.
   */
  #rowAt(clientY: number, clamp = false): bigint|undefined {
    const rows = this.#rows;
    if (!rows || this.#rowHeight === 0) {
      return undefined;
    }
    const box = this.#body.getBoundingClientRect();
    const y = clamp ?
        Math.min(Math.max(clientY - box.top, 0), Math.max(0, box.height - 1)) :
        clientY - box.top;
    const index = Math.floor(y / this.#rowHeight + rows.topOffset());
    const row = rows.topRow() + BigInt(Math.max(0, index));
    return row < rows.rowCount() ? row : undefined;
  }

  #onWheel(event: WheelEvent): void {
    event.preventDefault();
    const height = this.#rowHeight || 1;
    const unit = event.deltaMode === WheelEvent.DOM_DELTA_LINE ? 1 :
        event.deltaMode === WheelEvent.DOM_DELTA_PAGE           ? this.#fit :
                                                                  1 / height;
    this.#wheel += event.deltaY * unit;
    this.#options.onInput?.(event.timeStamp);
    if (!this.#wheelQueued) {
      this.#wheelQueued = true;
      requestAnimationFrame(() => {
        this.#wheelQueued = false;
        const rows = this.#wheel;
        this.#wheel = 0;
        if (rows !== 0) {
          this.#options.send(
              new view.TableScrolledT(this.#options.panel, rows));
        }
      });
    }
  }

  #onKey(event: KeyboardEvent): void {
    const panel = this.#options.panel;
    const intent = (() => {
      switch (event.key) {
        case 'ArrowUp':
        case 'ArrowDown':
          return new view.SelectionSteppedT(
              panel, event.key === 'ArrowUp', event.shiftKey);
        case 'PageUp':
        case 'PageDown':
          return new view.TablePagedT(panel, event.key === 'PageUp');
        case 'Home':
        case 'End':
          return new view.TableToEndT(panel, event.key === 'End');
        default:
          return undefined;
      }
    })();
    if (intent) {
      event.preventDefault();
      this.#options.onInput?.(event.timeStamp);
      this.#options.send(intent);
    }
  }

  #onPress(event: PointerEvent): void {
    if (event.button !== 0) {
      return;
    }
    this.element.focus();
    const row = this.#rowAt(event.clientY);
    if (row === undefined) {
      return;
    }
    this.#pressed = row;
    this.#body.setPointerCapture(event.pointerId);
    // Ctrl-click, or ⌘-click on macOS, adds the row or takes it out.
    const toggle = IS_MAC ? event.metaKey : event.ctrlKey;
    this.#options.send(new view.RowPressedT(
        this.#options.panel, row, event.shiftKey, toggle));
  }

  #onDrag(event: PointerEvent): void {
    if (this.#pressed === undefined) {
      return;
    }
    this.#dragY = event.clientY;
    this.#dragTo(event.clientY);
    const box = this.#body.getBoundingClientRect();
    if (outside(event.clientY, box.top, box.bottom) !== 0 &&
        this.#dragFrameAt === undefined) {
      this.#dragFrameAt = performance.now();
      requestAnimationFrame((now) => this.#dragFrame(now));
    }
  }

  /** The selection's end to the row by the pointer, the edge's if out. */
  #dragTo(clientY: number): void {
    const row = this.#rowAt(clientY, true);
    if (row !== undefined && row !== this.#pressed) {
      this.#pressed = row;
      this.#options.send(new view.RowDraggedT(this.#options.panel, row));
    }
  }

  /** A frame of a drag out of the rows: scrolls toward the pointer. */
  #dragFrame(now: number): void {
    const y = this.#dragY;
    const box = this.#body.getBoundingClientRect();
    const out = y === undefined || this.#pressed === undefined ?
        0 :
        outside(y, box.top, box.bottom);
    if (out === 0) {
      this.#dragFrameAt = undefined;
      return;
    }
    const seconds = (now - (this.#dragFrameAt ?? now)) / 1000;
    this.#dragFrameAt = now;
    const rows = dragRows(out, seconds, this.#fit);
    if (rows !== 0) {
      this.#options.send(new view.TableScrolledT(this.#options.panel, rows));
    }
    this.#dragTo(y!);
    requestAnimationFrame((next) => this.#dragFrame(next));
  }

  #onMenu(event: MouseEvent): void {
    // The page's menu, not VSCode's.
    event.preventDefault();
    const row = this.#rowAt(event.clientY);
    if (row === undefined) {
      return;
    }
    this.#options.send(new view.RowMenuOpenedT(this.#options.panel, row));
    this.#options.onRowMenu?.(row, event);
  }

  #onThumbPress(event: PointerEvent): void {
    if (event.button !== 0 || this.#thumb.hidden) {
      return;
    }
    event.preventDefault();
    const y = event.clientY - this.#track.getBoundingClientRect().top;
    const thumb = this.#rows?.thumb() ?? null;
    const onThumb = thumb !== null && y >= thumb.top() &&
        y < thumb.top() + thumb.height();
    this.#thumbGrab = onThumb ? y - thumb.top() : (thumb?.height() ?? 0) / 2;
    this.#track.setPointerCapture(event.pointerId);
    this.#options.send(
        new view.ThumbDraggedT(this.#options.panel, y - this.#thumbGrab));
  }

  #onThumbDrag(event: PointerEvent): void {
    if (this.#thumbGrab === undefined) {
      return;
    }
    const y = event.clientY - this.#track.getBoundingClientRect().top;
    this.#options.onInput?.(event.timeStamp);
    this.#options.send(
        new view.ThumbDraggedT(this.#options.panel, y - this.#thumbGrab));
  }

  #onThumbRelease(event: PointerEvent): void {
    if (this.#thumbGrab === undefined) {
      return;
    }
    this.#thumbGrab = undefined;
    this.#track.releasePointerCapture(event.pointerId);
    this.#options.send(new view.ThumbReleasedT(this.#options.panel));
  }
}
