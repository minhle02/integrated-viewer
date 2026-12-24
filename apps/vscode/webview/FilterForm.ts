// The dialog that adds a filter or changes one, as the desktop app's.

import {type Intent, view} from 'ivlogcat/web';

import {type ColorRef, type UserColors} from './core/UserColors.js';
import {CHOSEN_LEVELS, LEVEL_LETTERS} from './core/Words.js';
import {Dialog} from './Dialog.js';
import {applyLook, button, el} from './Dom.js';

const KINDS: [view.FilterKind, string][] = [
  [view.FilterKind.Positive, 'Positive'],
  [view.FilterKind.Negative, 'Negative'],
  [view.FilterKind.Color, 'Color'],
];

const STYLES: [view.UserColorStyle, string][] = [
  [view.UserColorStyle.Text, 'Color'],
  [view.UserColorStyle.Highlight, 'Highlight'],
];

/** As view.fbs numbers them: a color filter starts as Cyan. */
const CYAN = 4;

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
  readonly #none: HTMLButtonElement;
  readonly #picker: HTMLElement;
  readonly #trueSwatches: HTMLButtonElement[] = [];
  readonly #more: HTMLButtonElement;
  readonly #moreChip: HTMLElement;
  readonly #menu: HTMLElement;
  readonly #menuName: HTMLElement;
  readonly #menuGrid: HTMLElement;
  #menuSwatches: {color: ColorRef; element: HTMLButtonElement}[] = [];
  readonly #noColor: HTMLElement;
  readonly #styleValue: HTMLElement;
  readonly #styles: HTMLButtonElement[];
  readonly #preview: HTMLElement;
  readonly #levels: HTMLButtonElement[];
  readonly #patterns: HTMLInputElement[];
  readonly #cases: HTMLButtonElement[];
  readonly #apply: HTMLButtonElement;
  #id = 0;
  #isNew = true;
  #enabled = true;
  #kind = view.FilterKind.Positive;
  #color: ColorRef|null = null;
  #style = view.UserColorStyle.Text;
  #userColors: UserColors|undefined;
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
                               // A color filter has a color from the start.
                               if (kind === view.FilterKind.Color &&
                                   this.#color === null) {
                                 this.#color = {hue: CYAN, shade: this.#trueShade};
                               }
                               this.#refresh();
                             });
      return element;
    });

    this.#none = button({text: 'None', title: 'No color', className: 'toggle'},
                        () => {
                          this.#color = null;
                          this.#refresh();
                        });
    this.#moreChip = el('span', 'more-chip');
    this.#more = button({text: 'More colors', title: 'All 40 colors',
                         className: 'button more-colors'},
                        () => this.#toggleMenu());
    this.#more.prepend(this.#moreChip);
    this.#more.append(el('i', 'codicon codicon-chevron-down'));
    this.#menuName = el('b', '');
    this.#menuGrid = el('div', 'color-grid');
    this.#menu = el(
        'div', 'color-menu',
        el('div', 'color-menu-head', el('span', '', 'More colors'),
           this.#menuName),
        this.#menuGrid,
        el('div', 'color-menu-note', 'Middle row: the true colors'));
    this.#menu.hidden = true;
    this.#picker = el('div', 'color-picker', this.#more, this.#menu);
    this.#noColor = el('span', 'dim', 'none: its lines are hidden');
    this.#colorRow = row('Color', this.#picker, this.#none, this.#noColor);
    document.addEventListener('pointerdown', (event) => {
      if (!this.#menu.hidden && event.target instanceof Node &&
          !this.#picker.contains(event.target)) {
        this.#menu.hidden = true;
      }
    });

    this.#styles = STYLES.map(([style, label]) => button(
        {text: label, title: label, className: 'segment'}, () => {
          this.#style = style;
          this.#refresh();
        }));
    this.#preview = el('span', 'preview-text', 'Text');
    this.#styleValue = el(
        'div', 'style-value', el('div', 'segments', ...this.#styles),
        el('span', 'preview', this.#preview));
    const styleRow = row('Style', this.#styleValue);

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
        styleRow,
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

  /** The user colors, from the app, that the picker offers. */
  set colors(colors: UserColors|undefined) {
    if (colors === this.#userColors) {
      return;
    }
    this.#userColors = colors;
    this.#makeSwatches();
    this.#refresh();
  }

  openNew(): void {
    this.#id = 0;
    this.#isNew = true;
    this.#enabled = true;
    this.#kind = view.FilterKind.Positive;
    this.#color = null;
    this.#style = view.UserColorStyle.Text;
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
    const color = spec.userColor();
    this.#color =
        color === null ? null : {hue: color.hue(), shade: color.shade()};
    this.#style = spec.style();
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

  get #trueShade(): number {
    return this.#userColors?.trueShade ?? 2;
  }

  /** The squares of the picker, once the colors have come. */
  #makeSwatches(): void {
    const colors = this.#userColors;
    for (const swatch of this.#trueSwatches) {
      swatch.remove();
    }
    this.#trueSwatches.length = 0;
    this.#menuSwatches = [];
    this.#menuGrid.replaceChildren();
    if (!colors) {
      return;
    }
    const swatch = (color: ColorRef, onPick: () => void) => {
      const element = button(
          {title: colors.label(color), className: 'swatch'}, () => {
            this.#color = color;
            onPick();
            this.#refresh();
          });
      element.style.background = colors.rgb(color);
      return element;
    };
    for (let hue = 0; hue < colors.hues.length; ++hue) {
      this.#trueSwatches.push(
          swatch({hue, shade: colors.trueShade}, () => {}));
    }
    this.#picker.prepend(...this.#trueSwatches);
    for (let shade = 0; shade < colors.shades.length; ++shade) {
      // The true row is set apart from those above and below it.
      if (shade === colors.trueShade || shade === colors.trueShade + 1) {
        this.#menuGrid.append(el('span', 'color-gap'));
      }
      for (let hue = 0; hue < colors.hues.length; ++hue) {
        const color = {hue, shade};
        const element = swatch(color, () => {
          this.#menu.hidden = true;
        });
        element.addEventListener('pointerenter', () => {
          this.#menuName.textContent = colors.label(color);
        });
        this.#menuSwatches.push({color, element});
        this.#menuGrid.append(element);
      }
    }
  }

  #toggleMenu(): void {
    this.#menu.hidden = !this.#menu.hidden;
    this.#menuName.textContent =
        this.#color && this.#userColors ? this.#userColors.label(this.#color) :
                                          '';
  }

  #open(title: string): void {
    this.#menu.hidden = true;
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
    const color = this.#color;
    const same = (other: ColorRef) => color !== null &&
        color.hue === other.hue && color.shade === other.shade;
    this.#picker.hidden = negative;
    this.#none.hidden = negative || this.#kind !== view.FilterKind.Positive;
    pressed(this.#none, color === null);
    for (const [hue, element] of this.#trueSwatches.entries()) {
      pressed(element, same({hue, shade: this.#trueShade}));
    }
    for (const {color: shown, element} of this.#menuSwatches) {
      pressed(element, same(shown));
    }
    // A color that is not a true one shows on the button.
    const other = color !== null && color.shade !== this.#trueShade;
    this.#moreChip.hidden = !other;
    this.#moreChip.style.background =
        other && this.#userColors ? this.#userColors.rgb(color) : '';
    pressed(this.#more, other);
    this.#noColor.hidden = !negative;
    this.#styleValue.hidden = negative;
    for (const [index, [style]] of STYLES.entries()) {
      pressed(this.#styles[index]!, style === this.#style);
    }
    applyLook(this.#preview,
              this.#userColors?.look(color, this.#style) ?? null);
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
    const negative = this.#kind === view.FilterKind.Negative;
    const color = negative || this.#color === null ?
        null :
        new view.UserColorT(this.#color.hue, this.#color.shade);
    const spec = new view.FilterSpecT(
        this.#id, this.#kind, this.#enabled, this.#name.value,
        new view.PredicateT(
            this.#levelBits, matches[0] ?? null, matches[1] ?? null,
            matches[2] ?? null, matches[3] ?? null),
        color, negative ? view.UserColorStyle.Text : this.#style);
    this.#send(this.#isNew ? new view.FilterAddT(spec) :
                             new view.FilterChangeT(spec));
    this.#send(new view.FiltersApplyT());
    this.#dialog.hide();
  }
}
