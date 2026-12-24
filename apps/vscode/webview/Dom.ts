// Small helpers to make elements. Text is always set as text, never as markup.

import {type Look} from './core/UserColors.js';

export function el<K extends keyof HTMLElementTagNameMap>(
    tag: K, className = '',
    ...children: (Node|string)[]): HTMLElementTagNameMap[K] {
  const element = document.createElement(tag);
  if (className !== '') {
    element.className = className;
  }
  element.append(...children);
  return element;
}

/** A codicon. */
export function icon(name: string): HTMLElement {
  return el('i', `codicon codicon-${name}`);
}

/** A button with an icon and words, or an icon only, with a tooltip. */
export function button(
    options: {icon?: string; text?: string; title: string; className?: string},
    onClick: () => void): HTMLButtonElement {
  const element = el('button', options.className ?? 'button');
  element.type = 'button';
  element.title = options.title;
  if (options.icon) {
    element.append(icon(options.icon));
  }
  if (options.text) {
    element.append(options.text);
  } else {
    element.setAttribute('aria-label', options.title);
  }
  element.addEventListener('click', onClick);
  return element;
}

/**
 * Gives an element a filter's look: the class looked, and highlight for that
 * style, with the colors they use. Null takes the look away.
 */
export function applyLook(element: HTMLElement, look: Look|null): void {
  element.classList.toggle('looked', look !== null);
  element.classList.toggle('highlight', look?.highlight ?? false);
  element.style.setProperty('--look', look?.rgb ?? '');
  element.style.setProperty('--look-ink', look?.ink ?? '');
}
