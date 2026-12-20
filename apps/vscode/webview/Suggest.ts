// The drop-down of recent values under a field, drawn in HTML. The app finds the
// values that match the text of the field, and the state holds them. This class
// shows them, keeps which row the keys chose, and tells its owner what the user
// did.

import {type view} from 'ivlogcat/web';

import {emptyLine, moved, parts, shiftLeft, type SuggestionData} from './core/Suggestions.js';
import {el} from './Dom.js';

export interface SuggestHandlers {
  /** The user chose this value, with a click or with Enter on a row. */
  picked(text: string): void;
  /** Enter, with no row chosen. */
  entered(): void;
  /** The field lost the keyboard to something other than the drop-down. */
  left(): void;
}

/** The values of a state section, as plain data. */
export function suggestionData(
    list: view.Suggestion[]|undefined): SuggestionData[] {
  const found: SuggestionData[] = [];
  for (const one of list ?? []) {
    const marks: number[] = [];
    for (let at = 0; at < one.marksLength(); ++at) {
      marks.push(one.marks(at)!);
    }
    found.push({text: one.text() ?? '', distance: one.distance(), marks});
  }
  return found;
}

export class Suggest {
  readonly element: HTMLElement;
  readonly #input: HTMLInputElement;
  readonly #handlers: SuggestHandlers;
  #rows: SuggestionData[] = [];
  #selected: number|null = null;
  #open = false;

  constructor(
      field: HTMLElement, input: HTMLInputElement, handlers: SuggestHandlers) {
    this.#input = input;
    this.#handlers = handlers;
    this.element = el('div', 'suggestions');
    this.element.hidden = true;
    // A press on the drop-down must not take the keyboard from the field, so
    // that only the pick leaves it.
    this.element.addEventListener('mousedown', (event) => event.preventDefault());
    field.append(this.element);

    input.addEventListener('focus', () => this.#show());
    input.addEventListener('input', () => {
      this.#selected = null;
      this.#show();
    });
    input.addEventListener('blur', () => {
      this.#hide();
      handlers.left();
    });
    input.addEventListener('keydown', (event) => this.#key(event));
  }

  /** The matches for the text of the field, from the state. */
  update(rows: SuggestionData[]): void {
    this.#rows = rows;
    if (this.#selected !== null && this.#selected >= rows.length) {
      this.#selected = null;
    }
    if (this.#open) {
      this.#draw();
    }
  }

  get isOpen(): boolean {
    return this.#open;
  }

  #show(): void {
    this.#open = true;
    this.#draw();
  }

  #hide(): void {
    this.#open = false;
    this.#selected = null;
    this.element.hidden = true;
  }

  #key(event: KeyboardEvent): void {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      if (!this.#open) {
        this.#show();
      }
      this.#selected = moved(this.#selected, this.#rows.length, event.key);
      event.preventDefault();
      this.#draw();
    } else if (event.key === 'Enter') {
      const row = this.#selected === null ? undefined : this.#rows[this.#selected];
      this.#hide();
      if (row === undefined) {
        this.#handlers.entered();
      } else {
        this.#handlers.picked(row.text);
      }
    } else if (event.key === 'Escape' && this.#open) {
      // The first Escape closes the drop-down, and nothing else.
      event.stopPropagation();
      this.#hide();
    }
  }

  #draw(): void {
    this.element.replaceChildren();
    if (this.#rows.length === 0) {
      this.element.append(el('div', 'empty', emptyLine(this.#input.value)));
    }
    for (const [index, row] of this.#rows.entries()) {
      const text = el('span', 't');
      for (const part of parts(row.text, row.marks)) {
        text.append(part.marked ? el('b', '', part.text) : part.text);
      }
      const item = el('div', index === this.#selected ? 'item sel' : 'item', text);
      if (row.distance > 0) {
        item.append(el('span', 'chip', 'Did you mean'));
      }
      item.addEventListener('click', () => {
        this.#hide();
        this.#handlers.picked(row.text);
      });
      this.element.append(item);
    }
    this.element.hidden = false;
    // Inside the window: moved left when it would go past the right edge.
    this.element.style.left = '0px';
    const right = this.element.getBoundingClientRect().right;
    this.element.style.left = `${-shiftLeft(right, window.innerWidth)}px`;
  }
}
