// The pane beside the log: the filters, or the bookmarks.

import {type Intent, view} from 'ivlogcat/web';

import {textOf} from './core/CellText.js';
import {refOf, type UserColors} from './core/UserColors.js';
import {conditions, count} from './core/Words.js';
import {applyLook, button, el, icon} from './Dom.js';
import {FilterForm} from './FilterForm.js';

function labelOf(spec: view.FilterSpec): string {
  const name = spec.name() ?? '';
  if (name !== '') {
    return name;
  }
  const words = conditions(spec.when());
  return words === '' ? '(no condition)' : words;
}

function kindIcon(spec: view.FilterSpec): HTMLElement {
  const kind = spec.kind();
  const name = kind === view.FilterKind.Negative ? 'circle-slash' :
      kind === view.FilterKind.Color             ? 'symbol-color' :
                                                   'filter';
  const element = icon(name);
  element.title = kind === view.FilterKind.Negative ? 'Hides its lines' :
      kind === view.FilterKind.Color               ? 'Colors its lines' :
                                                     'Shows its lines';
  return element;
}

/** The name of a filter, in its color and style. */
function nameOf(spec: view.FilterSpec, colors: UserColors|undefined):
    HTMLElement {
  const name = el('span', 'filter-name', labelOf(spec));
  applyLook(name, colors?.look(refOf(spec.userColor()), spec.style()) ?? null);
  return name;
}

class FilterPane {
  readonly element: HTMLElement;
  readonly #send: (intent: Intent) => void;
  readonly #form: FilterForm;
  readonly #all: HTMLInputElement;
  readonly #list: HTMLElement;
  readonly #problems: HTMLElement;
  readonly #apply: HTMLButtonElement;
  #section: view.FiltersSection|undefined;
  #colors: UserColors|undefined;

  constructor(root: HTMLElement, send: (intent: Intent) => void) {
    this.#send = send;
    this.#form = new FilterForm(root, send);
    this.#all = el('input');
    this.#all.type = 'checkbox';
    this.#all.id = 'filters-all';
    this.#all.title = 'Use all filters, or none';
    this.#all.addEventListener(
        'change', () => send(new view.FiltersToggleAllT(this.#all.checked)));
    this.#list = el('div', 'list');
    this.#problems = el('div', 'problems');
    this.#apply = button(
        {text: 'Apply', title: 'Apply the filters',
         className: 'button primary'},
        () => send(new view.FiltersApplyT()));
    this.element = el(
        'div', 'filters', this.#list, this.#problems,
        el('div', 'pane-foot', this.#all,
           button(
               {icon: 'add', text: 'Add', title: 'Add a filter'},
               () => this.#form.openNew()),
           el('span', 'grow'), this.#apply));
  }

  render(section: view.FiltersSection|undefined,
         colors: UserColors|undefined): void {
    if (section === this.#section && colors === this.#colors) {
      return;
    }
    this.#section = section;
    this.#colors = colors;
    this.#form.colors = colors;
    const items: view.FilterSpec[] = [];
    for (let i = 0; i < (section?.itemsLength() ?? 0); ++i) {
      items.push(section!.items(i)!);
    }
    this.#all.checked = items.length > 0 && items.every((s) => s.enabled());
    this.#all.indeterminate = items.some((s) => s.enabled()) &&
        !this.#all.checked;
    this.#all.disabled = items.length === 0;
    this.#apply.disabled = !(section?.canApply() ?? false);
    this.#list.replaceChildren(
        ...(items.length === 0 ?
                [el('p', 'note', 'No filters. Press Add to add one.')] :
                items.map((spec, index) => this.#item(spec, index, items))));
    this.#problems.replaceChildren(
        ...this.#problem('Not applied.', section?.rejected() ?? null, items),
        ...this.#problem('Not used.', section?.colorError() ?? null, items));
  }

  #item(spec: view.FilterSpec, index: number, items: view.FilterSpec[]):
      HTMLElement {
    const id = spec.id();
    const check = el('input');
    check.type = 'checkbox';
    check.id = `filter-on-${id}`;
    check.checked = spec.enabled();
    check.addEventListener(
        'change', () => this.#send(new view.FilterToggleT(id, check.checked)));
    const label =
        el('label', 'item-label', kindIcon(spec), nameOf(spec, this.#colors));
    label.htmlFor = check.id;
    const words = conditions(spec.when());
    label.title = words;
    const up = button({icon: 'arrow-up', title: 'Move up', className: 'icon'},
                      () => this.#send(new view.FilterMoveT(id, true)));
    up.disabled = index === 0;
    const down = button(
        {icon: 'arrow-down', title: 'Move down', className: 'icon'},
        () => this.#send(new view.FilterMoveT(id, false)));
    down.disabled = index === items.length - 1;
    const item = el(
        'div', 'item', check, label,
        el('span', 'item-actions',
           button({icon: 'edit', title: 'Edit', className: 'icon'},
                  () => this.#form.openEdit(spec)),
           up, down,
           button({icon: 'close', title: 'Remove', className: 'icon'},
                  () => this.#send(new view.FilterRemoveT(id)))));
    item.addEventListener('dblclick', () => this.#form.openEdit(spec));
    return item;
  }

  #problem(what: string, problem: view.FilterProblem|null,
           items: view.FilterSpec[]): HTMLElement[] {
    if (problem === null) {
      return [];
    }
    const id = problem.filterId();
    const spec = items.find((item) => item.id() === id);
    const which = id === null || !spec ? 'Quick filter' : labelOf(spec);
    return [el('p', 'error', `${what} ${which}: ${problem.message() ?? ''}`)];
  }
}

class BookmarkPane {
  readonly element: HTMLElement;
  readonly #send: (intent: Intent) => void;
  readonly #list: HTMLElement;
  readonly #count: HTMLElement;
  #section: view.BookmarksSection|undefined;

  constructor(send: (intent: Intent) => void) {
    this.#send = send;
    this.#list = el('div', 'list');
    this.#count = el('span', 'dim');
    this.element =
        el('div', 'bookmarks', this.#list, el('div', 'pane-foot', this.#count));
  }

  render(section: view.BookmarksSection|undefined): void {
    if (section === this.#section) {
      return;
    }
    this.#section = section;
    const length = section?.itemsLength() ?? 0;
    const items: HTMLElement[] = [];
    for (let i = 0; i < length; ++i) {
      items.push(this.#item(section!.items(i)!));
    }
    this.#list.replaceChildren(
        ...(length === 0 ?
                [el('p', 'note', 'Right-click a line to bookmark it.')] :
                items));
    this.#count.textContent =
        `${count(length)} of ${count(section?.most() ?? 0)}`;
  }

  #item(bookmark: view.Bookmark): HTMLElement {
    const segment = bookmark.segment();
    const line = bookmark.line();
    const tag = textOf(bookmark.tagArray());
    const message = textOf(bookmark.messageArray());
    const text = el(
        'span', 'item-label', icon('bookmark'),
        el('span', 'number', count(bookmark.number())),
        `${tag}${tag === '' ? '' : ': '}${message}`);
    text.title = bookmark.hidden() ? 'Hidden by the filters' : message;
    const item = el(
        'div', `item${bookmark.hidden() ? ' hidden-line' : ''}`, text,
        el('span', 'item-actions',
           button({icon: 'close', title: 'Remove the bookmark',
                   className: 'icon'},
                  () => this.#send(new view.BookmarkRemoveT(segment, line)))));
    item.tabIndex = 0;
    const go = () => this.#send(new view.BookmarkPressT(segment, line));
    text.addEventListener('click', go);
    item.addEventListener('keydown', (event) => {
      if (event.key === 'Enter') {
        go();
      }
    });
    return item;
  }
}

export class SidePane {
  readonly element: HTMLElement;
  readonly #filters: FilterPane;
  readonly #bookmarks: BookmarkPane;
  readonly #tabs: HTMLButtonElement[];
  #showing: 'filters'|'bookmarks' = 'filters';

  constructor(root: HTMLElement, send: (intent: Intent) => void) {
    this.#filters = new FilterPane(root, send);
    this.#bookmarks = new BookmarkPane(send);
    this.#tabs = [
      button({text: 'FILTERS', title: 'Filters', className: 'pane-tab'},
             () => this.#show('filters')),
      button({text: 'BOOKMARKS', title: 'Bookmarks', className: 'pane-tab'},
             () => this.#show('bookmarks')),
    ];
    this.element = el(
        'div', 'pane', el('div', 'pane-tabs', ...this.#tabs),
        this.#filters.element, this.#bookmarks.element);
    this.#show('filters');
  }

  render(
      filters: view.FiltersSection|undefined,
      bookmarks: view.BookmarksSection|undefined,
      colors: UserColors|undefined): void {
    this.#filters.render(filters, colors);
    this.#bookmarks.render(bookmarks);
  }

  #show(which: 'filters'|'bookmarks'): void {
    this.#showing = which;
    this.#tabs[0]!.classList.toggle('on', which === 'filters');
    this.#tabs[1]!.classList.toggle('on', which === 'bookmarks');
    this.#filters.element.hidden = which !== 'filters';
    this.#bookmarks.element.hidden = which !== 'bookmarks';
  }

  get showing(): 'filters'|'bookmarks' {
    return this.#showing;
  }
}
