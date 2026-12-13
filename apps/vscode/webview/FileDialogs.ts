// The dialogs about files: putting the chosen files in order, and the check of
// their caches when it takes long enough to be seen.

import {type Intent, view} from 'ivlogcat/web';

import {count, fileName} from './core/Words.js';
import {Dialog} from './Dialog.js';
import {button, el} from './Dom.js';

/** A check quicker than this shows nothing, as in the desktop app. */
const CHECK_SHOWN_AFTER_MS = 300;

export class ArrangeDialog {
  readonly #dialog: Dialog;
  readonly #send: (intent: Intent) => void;
  readonly #list: HTMLElement;
  #shown: string|undefined;

  constructor(root: HTMLElement, send: (intent: Intent) => void) {
    this.#send = send;
    this.#dialog = new Dialog(root, 'arrange');
    this.#list = el('div', 'list');
    this.#dialog.body.append(
        el('p', 'dim',
           'Oldest first. Sorted by name: move any that are out of time ' +
               'order.'),
        this.#list,
        el('div', 'form-buttons',
           button({text: 'Cancel', title: 'Cancel'},
                  () => send(new view.FilesCancelT())),
           button({text: 'Open', title: 'Open these files',
                   className: 'button primary'},
                  () => send(new view.FilesOpenT()))));
  }

  render(files: view.FilesSection|undefined): void {
    if (!files?.arranging()) {
      this.#shown = undefined;
      this.#dialog.hide();
      return;
    }
    const paths: string[] = [];
    for (let i = 0; i < files.orderingLength(); ++i) {
      paths.push(files.ordering(i) ?? '');
    }
    const key = paths.join('\n');
    if (key === this.#shown) {
      return;
    }
    this.#shown = key;
    this.#list.replaceChildren(...paths.map((path, index) => {
      const up = button({icon: 'arrow-up', title: 'Move up', className: 'icon'},
                        () => this.#send(new view.FilesMoveT(index, true)));
      up.disabled = index === 0;
      const down = button(
          {icon: 'arrow-down', title: 'Move down', className: 'icon'},
          () => this.#send(new view.FilesMoveT(index, false)));
      down.disabled = index === paths.length - 1;
      const name = el('span', 'item-label', fileName(path));
      name.title = path;
      return el('div', 'item', name,
                el('span', 'item-actions shown', up, down,
                   button({icon: 'close', title: 'Leave it out',
                           className: 'icon'},
                          () => this.#send(new view.FilesRemoveT(index)))));
    }));
    if (!this.#dialog.shown) {
      this.#dialog.show(
          'Open files', () => this.#send(new view.FilesCancelT()));
    }
  }
}

export class CacheCheckDialog {
  readonly #dialog: Dialog;
  readonly #what: HTMLElement;
  readonly #fill: HTMLElement;
  readonly #count: HTMLElement;
  #since: number|undefined;
  #timer: ReturnType<typeof setTimeout>|undefined;
  #files: view.FilesSection|undefined;

  constructor(root: HTMLElement) {
    this.#dialog = new Dialog(root, 'check');
    this.#what = el('p', 'dim');
    this.#fill = el('span');
    this.#count = el('p', 'dim');
    this.#dialog.body.append(
        this.#what, el('div', 'meter wide', this.#fill), this.#count);
  }

  render(files: view.FilesSection|undefined): void {
    this.#files = files;
    const check = files?.check() ?? null;
    if (check === null) {
      this.#since = undefined;
      clearTimeout(this.#timer);
      this.#timer = undefined;
      this.#dialog.hide();
      return;
    }
    const now = performance.now();
    this.#since ??= now;
    const waited = now - this.#since;
    if (waited < CHECK_SHOWN_AFTER_MS) {
      this.#timer ??= setTimeout(() => {
        this.#timer = undefined;
        this.render(this.#files);
      }, CHECK_SHOWN_AFTER_MS - waited);
      return;
    }
    const total = Math.max(check.fileCount(), 1);
    const index = Math.min(check.fileIndex(), total - 1);
    const name = index < files!.openLength() ?
        fileName(files!.open(index) ?? '') :
        'the files';
    this.#what.textContent = `Checking the cache of ${name}`;
    this.#fill.style.width = `${Math.round((index / total) * 100)}%`;
    this.#count.textContent = `${count(index + 1)} of ${count(total)} files`;
    if (!this.#dialog.shown) {
      this.#dialog.show('Opening files');
    }
  }
}
