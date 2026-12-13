// A dialog over the tab, with the theme's colors. Escape cancels it.

import {el} from './Dom.js';

export class Dialog {
  readonly element: HTMLElement;
  readonly body: HTMLElement;
  readonly #title: HTMLElement;
  #onCancel: (() => void)|undefined;

  constructor(root: HTMLElement, className = '') {
    this.#title = el('h2');
    this.body = el('div', 'dialog-body');
    const box = el('div', `dialog ${className}`, this.#title, this.body);
    box.setAttribute('role', 'dialog');
    box.setAttribute('aria-modal', 'true');
    this.element = el('div', 'overlay', box);
    this.element.hidden = true;
    this.element.addEventListener('keydown', (event) => {
      if (event.key === 'Escape' && this.#onCancel) {
        event.stopPropagation();
        this.#onCancel();
      }
    });
    root.append(this.element);
  }

  get shown(): boolean {
    return !this.element.hidden;
  }

  /** Shows it. Escape calls `onCancel`, if there is one. */
  show(title: string, onCancel?: () => void): void {
    this.#title.textContent = title;
    this.#onCancel = onCancel;
    this.element.hidden = false;
  }

  hide(): void {
    this.element.hidden = true;
  }
}
