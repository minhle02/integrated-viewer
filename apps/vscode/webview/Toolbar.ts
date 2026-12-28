// The bar over the log, in two rows as the desktop app's: where the files come
// from; then the quick filter and the levels over the search, which end
// together; then the buttons that follow the end and show the pane.

import {type Intent, view} from 'ivlogcat/web';

import {CHOSEN_LEVELS, LEVEL_LETTERS} from './core/Words.js';
import {button, el, icon} from './Dom.js';
import {Suggest, suggestionData} from './Suggest.js';

/** How long typing must pause before the quick filter is applied. */
const QUICK_PAUSE_MS = 300;
/** The dimmed text of the search field, for each place of the Re button. */
const SEARCH_HINT_WORDS = 'Fuzzy word search of the line';
const SEARCH_HINT_REGEX = 'Search the whole line with a regex';

/** A toggle drawn as a small button, such as "Aa". */
function toggle(text: string, title: string, onClick: () => void):
    HTMLButtonElement {
  const element = el('button', 'toggle', text);
  element.type = 'button';
  element.title = title;
  element.setAttribute('aria-pressed', 'false');
  element.addEventListener('click', onClick);
  return element;
}

function setOn(element: HTMLElement, on: boolean): void {
  element.classList.toggle('on', on);
  element.setAttribute('aria-pressed', String(on));
}

/** A text field with toggles inside it. */
class Field {
  readonly element: HTMLElement;
  readonly input: HTMLInputElement;
  /** Its drop-down of recent values, once the owner has made it. */
  suggest: Suggest|undefined;

  constructor(id: string, placeholder: string, ...toggles: HTMLElement[]) {
    this.input = el('input');
    this.input.id = id;
    this.input.type = 'text';
    this.input.placeholder = placeholder;
    this.input.spellcheck = false;
    this.input.setAttribute('aria-label', placeholder);
    this.element = el('label', 'field', this.input, ...toggles);
  }

  /** Shows what the app holds, unless the user is typing in it. */
  show(value: string): void {
    if (document.activeElement !== this.input && this.input.value !== value) {
      this.input.value = value;
    }
  }
}

/** One field of the quick filter, and whether it matches case. */
class QuickField extends Field {
  readonly #case: HTMLButtonElement;
  #ignoreCase = true;

  constructor(
      id: string, name: string, changed: () => void, committed: () => void,
      caseSet: (matchCase: boolean) => void) {
    const matchCase = toggle('Aa', 'Match case', () => {
      this.#ignoreCase = !this.#ignoreCase;
      setOn(this.#case, !this.#ignoreCase);
      caseSet(!this.#ignoreCase);
    });
    super(id, name, matchCase);
    this.#case = matchCase;
    this.input.addEventListener('input', () => changed());
    this.suggest = new Suggest(this.element, this.input, {
      picked: (text) => {
        this.input.value = text;
        committed();
      },
      entered: committed,
      left: committed,
    });
  }

  get match(): view.MatchT|null {
    return this.input.value === '' ?
        null :
        new view.MatchT(this.input.value, this.#ignoreCase);
  }

  showMatch(match: view.Match|null, matchCase: boolean): void {
    this.show(match?.pattern() ?? '');
    if (document.activeElement !== this.input) {
      this.#ignoreCase = match?.ignoreCase() ?? !matchCase;
      setOn(this.#case, !this.#ignoreCase);
    }
  }
}

export interface ToolbarActions {
  send(intent: Intent): void;
  togglePane(): void;
}

export class Toolbar {
  readonly element: HTMLElement;
  /** Where a tab of files has Open, and a tab of a stream its controls. */
  readonly source: HTMLElement;
  readonly #actions: ToolbarActions;
  readonly #levels: HTMLButtonElement[];
  readonly #quick: QuickField[];
  readonly #quickClear: HTMLButtonElement;
  readonly #search: Field;
  readonly #searchCase: HTMLButtonElement;
  readonly #searchRegex: HTMLButtonElement;
  readonly #follow: HTMLButtonElement;
  readonly #pane: HTMLButtonElement;
  #quickTimer: ReturnType<typeof setTimeout>|undefined;
  #searchIgnoreCase = true;
  #regex = false;

  constructor(actions: ToolbarActions) {
    this.#actions = actions;
    const send = actions.send;
    this.source = el('div', 'group');

    this.#levels = CHOSEN_LEVELS.map((level) => {
      const letter = LEVEL_LETTERS[level]!;
      const mark = level === 4 ? ' m2' : level >= 5 && level <= 6 ? ' m0' : '';
      const element =
          toggle(letter, `Show level ${letter}`,
                 () => send(new view.LevelToggleT(level)));
      element.className = `toggle level${mark}`;
      return element;
    });

    const quickChanged = () => this.#quickChanged();
    const names = ['PID', 'TID', 'Tag', 'Message'];
    this.#quick = names.map(
        (name, index) => new QuickField(
            `quick-${name.toLowerCase()}`, name, quickChanged,
            () => this.#quickCommitted(index),
            (matchCase) => send(new view.QuickCaseT(index, matchCase))));
    this.#quick[0]!.element.classList.add('narrow');
    this.#quick[1]!.element.classList.add('narrow');
    this.#quick[3]!.element.classList.add('grow');
    this.#quickClear = button(
        {icon: 'clear-all', title: 'Clear the quick filter',
         className: 'icon'},
        () => {
          for (const field of this.#quick) {
            field.input.value = '';
          }
          clearTimeout(this.#quickTimer);
          send(new view.QuickClearT());
        });

    this.#searchCase = toggle('Aa', 'Match case', () => {
      this.#searchIgnoreCase = !this.#searchIgnoreCase;
      this.#searchEdited();
    });
    this.#searchRegex = toggle('.*', 'Regular expression', () => {
      send(new view.SearchRegexT(!this.#regex));
    });
    this.#search = new Field(
        'search', SEARCH_HINT_WORDS, icon('search'), this.#searchCase,
        this.#searchRegex);
    this.#search.element.classList.add('search');
    this.#search.input.addEventListener('input', () => this.#searchEdited());
    // The drop-down handles Enter and the first Escape. It is made first, so
    // that its listeners run first and an Escape that closes it stops there.
    this.#search.suggest = new Suggest(
        this.#search.element, this.#search.input, {
          picked: (text) => {
            this.#search.input.value = text;
            this.#searchEdited();
            send(new view.SearchT());
          },
          entered: () => send(new view.SearchT()),
          // Leaving the search field starts no search.
          left: () => {},
        });
    this.#search.input.addEventListener('keydown', (event) => {
      if (event.key === 'Escape' && this.#search.input.value !== '' &&
          !event.cancelBubble) {
        event.stopPropagation();
        this.#search.input.value = '';
        send(new view.SearchClearT());
      }
    });

    this.#follow = button(
        {icon: 'fold-down', title: 'Follow the newest line', className: 'icon'},
        () => send(new view.TableToEndT(view.PanelId.Log, true)));
    this.#pane = button(
        {icon: 'filter', title: 'Filters and bookmarks', className: 'icon'},
        () => actions.togglePane());

    this.#search.element.classList.add('grow');

    this.element = el(
        'div', 'toolbar', this.source, el('span', 'separator'),
        el('div', 'find',
           el('div', 'find-row', ...this.#quick.map((field) => field.element),
              this.#quickClear, el('div', 'levels', ...this.#levels)),
           el('div', 'find-row', this.#search.element)),
        el('span', 'separator'), el('div', 'group', this.#follow, this.#pane));
  }

  focusSearch(): void {
    this.#search.input.focus();
    this.#search.input.select();
  }

  render(
      filters: view.FiltersSection|undefined,
      search: view.SearchSection|undefined, log: view.LogSection|undefined,
      paneShown: boolean): void {
    const quick = filters?.quick() ?? null;
    const levels = quick?.levels() ?? 0;
    for (const [index, element] of this.#levels.entries()) {
      setOn(element, (levels & (1 << CHOSEN_LEVELS[index]!)) !== 0);
    }
    for (const [index, field] of this.#quick.entries()) {
      const list = filters?.suggestions(index) ?? null;
      const rows: view.Suggestion[] = [];
      for (let at = 0; list !== null && at < list.itemsLength(); ++at) {
        rows.push(list.items(at)!);
      }
      field.suggest?.update(suggestionData(rows));
    }
    const found: view.Suggestion[] = [];
    for (let at = 0; at < (search?.suggestionsLength() ?? 0); ++at) {
      found.push(search!.suggestions(at)!);
    }
    this.#search.suggest?.update(suggestionData(found));
    const matches =
        [quick?.pid(), quick?.tid(), quick?.tag(), quick?.message()];
    for (const [index, field] of this.#quick.entries()) {
      field.showMatch(
          matches[index] ?? null, filters?.quickMatchCase(index) ?? false);
    }
    const rejected = filters?.quickRejected() ?? false;
    for (const field of this.#quick) {
      field.element.classList.toggle('invalid', rejected);
    }
    this.#quickClear.hidden = !(filters?.quickSet() ?? false) &&
        this.#quick.every((field) => field.input.value === '');

    this.#search.show(search?.pattern() ?? '');
    if (document.activeElement !== this.#search.input) {
      this.#searchIgnoreCase = search?.ignoreCase() ?? true;
    }
    this.#regex = search?.regex() ?? false;
    setOn(this.#searchCase, !this.#searchIgnoreCase);
    setOn(this.#searchRegex, this.#regex);
    const hint = this.#regex ? SEARCH_HINT_REGEX : SEARCH_HINT_WORDS;
    this.#search.input.placeholder = hint;
    this.#search.input.setAttribute('aria-label', hint);
    this.#search.element.classList.toggle(
        'invalid', (search?.refusal() ?? null) !== null);

    setOn(this.#follow, log?.rows()?.following() ?? false);
    setOn(this.#pane, paneShown);
  }

  #quickChanged(): void {
    const [pid, tid, tag, message] = this.#quick.map((field) => field.match);
    this.#actions.send(new view.QuickEditT(pid, tid, tag, message));
    clearTimeout(this.#quickTimer);
    this.#quickTimer = setTimeout(
        () => this.#actions.send(new view.QuickApplyT()), QUICK_PAUSE_MS);
  }

  /** The user left a quick field: Enter, a click outside, Tab, or a pick. */
  #quickCommitted(field: number): void {
    const [pid, tid, tag, message] = this.#quick.map((one) => one.match);
    this.#actions.send(new view.QuickEditT(pid, tid, tag, message));
    clearTimeout(this.#quickTimer);
    this.#actions.send(new view.QuickCommitT(field));
  }

  #searchEdited(): void {
    this.#actions.send(new view.SearchEditT(
        this.#search.input.value, this.#searchIgnoreCase));
  }
}
