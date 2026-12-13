// A right-click menu drawn by the page, in VSCode's menu colors. VSCode's own
// menu has fixed titles, and could not say how many lines a copy takes.

import type {MenuItem} from './core/RowMenuItems.js';
import {el} from './Dom.js';

export class ContextMenu {
  readonly #element: HTMLElement;
  #close: (() => void)|undefined;

  constructor(root: HTMLElement) {
    this.#element = el('div', 'menu');
    this.#element.setAttribute('role', 'menu');
    this.#element.hidden = true;
    root.append(this.#element);
  }

  /** Shows the items at a point; `chosen` is told the one picked. */
  open(x: number, y: number, items: MenuItem[],
       chosen: (item: MenuItem) => void): void {
    this.close();
    if (items.length === 0) {
      return;
    }
    const buttons = items.map((item) => {
      const button = el(
          'button', 'menu-item', el('span', 'menu-label', item.label),
          el('span', 'menu-key', item.shortcut ?? ''));
      button.type = 'button';
      button.setAttribute('role', 'menuitem');
      button.disabled = item.disabled ?? false;
      button.addEventListener('click', () => {
        this.close();
        chosen(item);
      });
      button.addEventListener(
          'pointerenter', () => button.disabled || button.focus());
      return item.separated ?
          [el('div', 'menu-separator'), button] :
          [button];
    });
    const menu = this.#element;
    menu.replaceChildren(...buttons.flat());
    menu.hidden = false;
    // Inside the page: to the other side of the point where it would not fit.
    const {width, height} = menu.getBoundingClientRect();
    const left = x + width > innerWidth ? Math.max(0, x - width) : x;
    const top = y + height > innerHeight ? Math.max(0, y - height) : y;
    menu.style.left = `${left}px`;
    menu.style.top = `${top}px`;

    const usable = () => [...menu.querySelectorAll<HTMLButtonElement>(
                              '.menu-item:not(:disabled)')];
    const before = document.activeElement as HTMLElement | null;
    usable()[0]?.focus();
    const onKey = (event: KeyboardEvent) => {
      const all = usable();
      const at = all.indexOf(document.activeElement as HTMLButtonElement);
      if (event.key === 'Escape') {
        this.close();
        before?.focus();
      } else if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
        const step = event.key === 'ArrowDown' ? 1 : -1;
        all[(at + step + all.length) % all.length]?.focus();
      } else {
        return;
      }
      event.preventDefault();
      event.stopPropagation();
    };
    const onPress = (event: PointerEvent) => {
      if (!menu.contains(event.target as Node)) {
        this.close();
      }
    };
    const onAway = () => this.close();
    document.addEventListener('keydown', onKey, true);
    document.addEventListener('pointerdown', onPress, true);
    document.addEventListener('wheel', onAway, true);
    window.addEventListener('resize', onAway);
    window.addEventListener('blur', onAway);
    this.#close = () => {
      document.removeEventListener('keydown', onKey, true);
      document.removeEventListener('pointerdown', onPress, true);
      document.removeEventListener('wheel', onAway, true);
      window.removeEventListener('resize', onAway);
      window.removeEventListener('blur', onAway);
      menu.hidden = true;
      menu.replaceChildren();
    };
  }

  close(): void {
    const close = this.#close;
    this.#close = undefined;
    close?.();
  }
}
