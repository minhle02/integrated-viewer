// A right-click menu drawn by the page, in VSCode's menu colors. VSCode's own
// menu has fixed titles, and could not say how many lines a copy takes.

import type {MenuItem} from './core/RowMenuItems.js';
import {el, icon} from './Dom.js';

/** From the top of a menu to its first item: its padding and border. */
const SUB_OFFSET = 5;

/** The usable items of a menu, in order. */
function usable(menu: HTMLElement): HTMLButtonElement[] {
  return [...menu.querySelectorAll<HTMLButtonElement>(
      '.menu-item:not(:disabled)')];
}

export class ContextMenu {
  readonly #element: HTMLElement;
  /** The open sub-menu, beside its item. */
  readonly #sub: HTMLElement;
  #close: (() => void)|undefined;

  constructor(root: HTMLElement) {
    this.#element = el('div', 'menu');
    this.#sub = el('div', 'menu');
    for (const menu of [this.#element, this.#sub]) {
      menu.setAttribute('role', 'menu');
      menu.hidden = true;
      root.append(menu);
    }
  }

  /** Shows the items at a point; `chosen` is told the one picked. */
  open(x: number, y: number, items: MenuItem[],
       chosen: (item: MenuItem) => void): void {
    this.close();
    if (items.length === 0) {
      return;
    }
    const menu = this.#element;
    const sub = this.#sub;
    const itemOf = new Map<HTMLButtonElement, MenuItem>();
    // The item whose sub-menu is open.
    let parent: HTMLButtonElement|null = null;
    let subLeft = false;  // it is at the left, for want of room at the right

    const closeSub = () => {
      parent?.classList.remove('open');
      parent = null;
      sub.hidden = true;
      sub.replaceChildren();
    };
    const buttonsOf = (list: MenuItem[]) => list.flatMap((item) => {
      const button = el(
          'button', 'menu-item', el('span', 'menu-label', item.label),
          item.items ? icon('chevron-right') :
                       el('span', 'menu-key', item.shortcut ?? ''));
      button.type = 'button';
      button.setAttribute('role', 'menuitem');
      button.disabled = item.disabled ?? false;
      itemOf.set(button, item);
      if (item.items) {
        button.setAttribute('aria-haspopup', 'menu');
        button.addEventListener('click', () => openSub(button, true));
      } else {
        button.addEventListener('click', () => {
          this.close();
          chosen(item);
        });
      }
      return item.separated ? [el('div', 'menu-separator'), button] : [button];
    });
    const openSub = (from: HTMLButtonElement, focus: boolean) => {
      if (parent !== from) {
        closeSub();
        parent = from;
        from.classList.add('open');
        sub.replaceChildren(...buttonsOf(itemOf.get(from)?.items ?? []));
        sub.hidden = false;
        // Its first item level with the item, and all of it in the page.
        const box = from.getBoundingClientRect();
        const {width, height} = sub.getBoundingClientRect();
        subLeft = box.right + width > innerWidth;
        const left = subLeft ? Math.max(0, box.left - width) : box.right;
        const top =
            Math.max(0, Math.min(box.top - SUB_OFFSET, innerHeight - height));
        sub.style.left = `${left}px`;
        sub.style.top = `${top}px`;
      }
      if (focus) {
        usable(sub)[0]?.focus();
      }
    };

    menu.replaceChildren(...buttonsOf(items));
    menu.hidden = false;
    // Inside the page: to the other side of the point where it would not fit.
    const {width, height} = menu.getBoundingClientRect();
    const left = x + width > innerWidth ? Math.max(0, x - width) : x;
    const top = y + height > innerHeight ? Math.max(0, y - height) : y;
    menu.style.left = `${left}px`;
    menu.style.top = `${top}px`;

    // The mouse on an item opens its sub-menu, or closes the one open. On the
    // way to the open sub-menu it may cross other items: those wait.
    // Every listener goes when the menu closes.
    const listening = new AbortController();
    const signal = listening.signal;
    menu.addEventListener('pointermove', (event) => {
      const button = (event.target as HTMLElement)
                         .closest<HTMLButtonElement>('.menu-item');
      if (button === null) {
        return;
      }
      if (button !== parent) {
        const toward = parent !== null &&
            (subLeft ? event.movementX < 0 : event.movementX > 0);
        if (toward) {
          return;
        }
        if (itemOf.get(button)?.items && !button.disabled) {
          openSub(button, false);
        } else {
          closeSub();
        }
      }
      if (!button.disabled) {
        button.focus();
      }
    }, {signal});
    sub.addEventListener('pointermove', (event) => {
      const button = (event.target as HTMLElement)
                         .closest<HTMLButtonElement>('.menu-item');
      if (button !== null && !button.disabled) {
        button.focus();
      }
    }, {signal});

    const before = document.activeElement as HTMLElement | null;
    usable(menu)[0]?.focus();
    const onKey = (event: KeyboardEvent) => {
      const active = document.activeElement as HTMLButtonElement | null;
      const inSub = active !== null && sub.contains(active);
      const all = usable(inSub ? sub : menu);
      const at = all.indexOf(active as HTMLButtonElement);
      if (inSub && (event.key === 'Escape' || event.key === 'ArrowLeft')) {
        const from = parent;
        closeSub();
        from?.focus();
      } else if (event.key === 'Escape') {
        this.close();
        before?.focus();
      } else if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
        const step = event.key === 'ArrowDown' ? 1 : -1;
        const next = all[(at + step + all.length) % all.length];
        if (!inSub && next !== parent) {
          closeSub();
        }
        next?.focus();
      } else if (event.key === 'ArrowRight' && !inSub && active !== null &&
                 itemOf.get(active)?.items) {
        openSub(active, true);
      } else {
        return;
      }
      event.preventDefault();
      event.stopPropagation();
    };
    const onPress = (event: PointerEvent) => {
      const target = event.target as Node;
      if (!menu.contains(target) && !sub.contains(target)) {
        this.close();
      }
    };
    const onAway = () => this.close();
    document.addEventListener('keydown', onKey, {capture: true, signal});
    document.addEventListener('pointerdown', onPress, {capture: true, signal});
    document.addEventListener('wheel', onAway, {capture: true, signal});
    window.addEventListener('resize', onAway, {signal});
    window.addEventListener('blur', onAway, {signal});
    this.#close = () => {
      listening.abort();
      closeSub();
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
