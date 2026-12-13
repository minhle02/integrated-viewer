// The selected line in full, and the status line.

import type {view} from 'ivlogcat/web';

import {textOf} from './core/CellText.js';
import type {StatusItem} from './core/Status.js';
import {count, fileName} from './core/Words.js';
import {el} from './Dom.js';

export class DetailPane {
  readonly element: HTMLElement;
  readonly #title: HTMLElement;
  readonly #fields: HTMLElement;
  #shown: view.Detail|null|undefined;

  constructor() {
    this.#title = el('span', '', 'SELECTED LINE');
    this.#fields = el('dl');
    this.element =
        el('div', 'detail', el('div', 'caption', this.#title), this.#fields);
  }

  render(detail: view.Detail|null): void {
    if (detail === this.#shown) {
      return;
    }
    this.#shown = detail;
    if (detail === null) {
      this.#title.textContent = 'SELECTED LINE';
      this.#fields.replaceChildren(
          el('p', 'note', 'Click a line to see all of it'));
      return;
    }
    this.#title.textContent = `SELECTED LINE ${count(detail.line())}`;
    const fields: [string, string][] = [
      ['File', fileName(detail.file() ?? '')],
      ['Time', textOf(detail.timeArray())],
      ['Level', textOf(detail.levelArray())],
      ['PID', textOf(detail.pidArray())],
      ['TID', textOf(detail.tidArray())],
      ['Tag', textOf(detail.tagArray())],
      ['Message', textOf(detail.messageArray())],
    ];
    this.#fields.replaceChildren(...fields.flatMap(
        ([name, value]) => [el('dt', '', name), el('dd', '', value)]));
    const file = this.#fields.querySelector('dd');
    if (file) {
      file.title = detail.file() ?? '';
    }
  }
}

export function drawStatus(element: HTMLElement, items: StatusItem[]): void {
  element.replaceChildren(...items.map((item) => {
    const span = el('span', item.wrong ? 'error' : '', item.text);
    if (item.dot) {
      span.prepend(el('span', `dot ${item.dot}`));
    }
    if (item.bar !== undefined) {
      const fill = el('span');
      fill.style.width = `${Math.round(item.bar * 100)}%`;
      span.append(el('span', 'meter', fill));
    }
    return span;
  }));
}
