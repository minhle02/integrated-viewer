// The dialog that adds a filter or changes one, as the desktop app's.

import {type Intent, view} from 'ivlogcat/web';

import {CHOSEN_LEVELS, LEVEL_LETTERS} from './core/Words.js';
import {Dialog} from './Dialog.js';
import {button, el} from './Dom.js';

const KINDS: [view.FilterKind, string][] = [
  [view.FilterKind.Positive, 'Positive'],
  [view.FilterKind.Negative, 'Negative'],
  [view.FilterKind.Color, 'Color'],
];

const COLORS = 10;

const FIELDS = ['PID', 'TID', 'Tag', 'Message'] as const;

/** A row of the form: its label, and what it holds. */
function row(label: string, ...content: (Node|string)[]): HTMLElement {
  return el('div', 'form-row', el('span', 'form-label', label),
            el('div', 'form-value', ...content));
}

function pressed(element: HTMLElement, on: boolean): void {
  element.classList.toggle('on', on);
  element.setAttribute('aria-pressed', String(on));
}

export class FilterForm {
  readonly #dialog: Dialog;
  readonly #send: (intent: Intent) => void;
  readonly #name: HTMLInputElement;
  readonly #kinds: HTMLButtonElement[];
  readonly #colorRow: HTMLElement;
  readonly #colors: HTMLButtonElement[];
  readonly #noColor: HTMLElement;
  readonly #levels: HTMLButtonElement[];
  readonly #patterns: HTMLInputElement[];
  readonly #cases: HTMLButtonElement[];
  readonly #apply: HTMLButtonElement;
  #id = 0;
  #isNew = true;
  #enabled = true;
  #kind = view.FilterKind.Positive;
  #color: number|null = null;
  #levelBits = 0;
  #matchCase = [false, false, false, false];

  constructor(root: HTMLElement, send: (intent: Intent) => void) {
    this.#send = send;
    this.#dialog = new Dialog(root, 'filter-form');

    this.#name = el('input');
    this.#name.id = 'filter-name';
    this.#name.placeholder = 'Optional';

    this.#kinds = KINDS.map(([kind, label]) => {
      const element = button({text: label, title: label, className: 'segment'},
                             () => {
                               this.#kind = kind;
                               this.#refresh();
                             });
      return element;
    });

    const none = button({text: 'None', title: 'No color', className: 'segment'},
                        () => {
                          this.#color = null;
                          this.#refresh();
                        });
    this.#colors = [none];
    for (let color = 0; color < COLORS; ++color) {
      const swatch = button(
          {title: `Color ${color + 1}`, className: `swatch m${color}`}, () => {
            this.#color = color;
            this.#refresh();
          });
      this.#colors.push(swatch);
    }
    this.#noColor = el('span', 'dim', 'none: its lines are hidden');
    this.#colorRow = row('Color', ...this.#colors, this.#noColor);

    this.#levels = CHOSEN_LEVELS.map((level) => button(
        {text: LEVEL_LETTERS[level]!, title: `Level ${LEVEL_LETTERS[level]}`,
         className: 'toggle level'},
        () => {
          this.#levelBits ^= 1 << level;
          this.#refresh();
        }));

    this.#patterns = FIELDS.map((field) => {
      const input = el('input');
      input.id = `filter-${field.toLowerCase()}`;
      input.spellcheck = false;
      input.addEventListener('input', () => this.#refresh());
      return input;
    });
    this.#cases = FIELDS.map((_, index) => button(
        {text: 'Aa', title: 'Match case', className: 'toggle'}, () => {
          this.#matchCase[index] = !this.#matchCase[index];
          this.#refresh();
        }));

    this.#apply = button(
        {text: 'Apply', title: 'Apply', className: 'button primary'},
        () => this.#done());
    const cancel = button(
        {text: 'Cancel', title: 'Cancel'}, () => this.#dialog.hide());

    this.#dialog.body.append(
        row('Name', this.#name),
        row('Kind', el('div', 'segments', ...this.#kinds)), this.#colorRow,
        row('Levels', ...this.#levels, el('span', 'dim', 'none chosen: any')),
        ...FIELDS.map((field, index) => row(
            field, el('label', 'field', this.#patterns[index]!,
                      this.#cases[index]!))),
        el('div', 'form-buttons', cancel, this.#apply));
    this.#dialog.body.addEventListener('keydown', (event) => {
      if (event.key === 'Enter' && event.target instanceof HTMLInputElement &&
          !this.#apply.disabled) {
        this.#done();
      }
    });
  }

  openNew(): void {
    this.#id = 0;
    this.#isNew = true;
    this.#enabled = true;
    this.#kind = view.FilterKind.Positive;
    this.#color = null;
    this.#levelBits = 0;
    this.#name.value = '';
    for (const [index, input] of this.#patterns.entries()) {
      input.value = '';
      this.#matchCase[index] = false;
    }
    this.#open('Add filter');
  }

  openEdit(spec: view.FilterSpec): void {
    this.#id = spec.id();
    this.#isNew = false;
    this.#enabled = spec.enabled();
    this.#kind = spec.kind();
    this.#color = spec.color();
    this.#name.value = spec.name() ?? '';
    const when = spec.when();
    this.#levelBits = when?.levels() ?? 0;
    const matches =
        [when?.pid(), when?.tid(), when?.tag(), when?.message()];
    for (const [index, input] of this.#patterns.entries()) {
      const match = matches[index] ?? null;
      input.value = match?.pattern() ?? '';
      this.#matchCase[index] = match !== null && !match.ignoreCase();
    }
    this.#open('Edit filter');
  }

  #open(title: string): void {
    this.#refresh();
    this.#dialog.show(title, () => this.#dialog.hide());
    this.#name.focus();
  }

  /**
   * Whether nothing is asked: the dialog has no condition, so the filter would
   * match every line. The desktop app's dialog refuses it the same way.
   */
  #blank(): boolean {
    return this.#levelBits === 0 &&
        this.#patterns.every((input) => input.value === '');
  }

  #refresh(): void {
    for (const [index, [kind]] of KINDS.entries()) {
      pressed(this.#kinds[index]!, kind === this.#kind);
    }
    const negative = this.#kind === view.FilterKind.Negative;
    for (const [index, element] of this.#colors.entries()) {
      element.hidden = negative;
      pressed(element,
              index === 0 ? this.#color === null : this.#color === index - 1);
    }
    this.#noColor.hidden = !negative;
    for (const [index, element] of this.#levels.entries()) {
      pressed(element, (this.#levelBits & (1 << CHOSEN_LEVELS[index]!)) !== 0);
    }
    for (const [index, element] of this.#cases.entries()) {
      pressed(element, this.#matchCase[index]!);
    }
    this.#apply.disabled = this.#blank();
  }

  #done(): void {
    const matches = this.#patterns.map(
        (input, index) => input.value === '' ?
            null :
            new view.MatchT(input.value, !this.#matchCase[index]));
    const spec = new view.FilterSpecT(
        this.#id, this.#kind, this.#enabled, this.#name.value,
        this.#kind === view.FilterKind.Negative ? null : this.#color,
        new view.PredicateT(
            this.#levelBits, matches[0] ?? null, matches[1] ?? null,
            matches[2] ?? null, matches[3] ?? null));
    this.#send(this.#isNew ? new view.FilterAddT(spec) :
                             new view.FilterChangeT(spec));
    this.#send(new view.FiltersApplyT());
    this.#dialog.hide();
  }
}
