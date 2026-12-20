// The settings of the viewer, as the extension keeps them: one entry of the
// extension's globalState for each section, named `iv:<profile>:<section>`,
// with the text of the section, in TOML. The extension does not read the text:
// the app does, in the page. See docs/features/kvstorage/DESIGN.md.

/** The part of vscode.Memento that is used. */
export interface Memento {
  keys(): readonly string[];
  get<T>(key: string): T|undefined;
  update(key: string, value: unknown): PromiseLike<void>;
}

/** The only profile there is. */
const PROFILE = 'default';
const PREFIX = `iv:${PROFILE}:`;

/** A section name, or one with the suffix of a set-aside section. */
const SECTION_NAME = /^[a-z0-9-]+(\.[a-z0-9-]+)*$/;

/**
 * The most text that a page may keep in one entry. A section has 64 KB at the
 * most. A set-aside one can be larger, as it is the text of a file that a person
 * has written.
 */
export const MOST_BYTES = 1024 * 1024;

/** Is told a section that one tab kept: its text, or null if it is gone. */
export type SettingListener =
    (section: string, text: string|null, from: unknown) => void;

export class Settings {
  readonly #state: Memento;
  readonly #listeners = new Set<SettingListener>();

  constructor(state: Memento) {
    this.#state = state;
  }

  /**
   * The text of each section, by name. What a page starts with. The sections
   * that are set aside are not in it.
   */
  sections(): Record<string, string> {
    const sections: Record<string, string> = {};
    for (const key of this.#state.keys()) {
      if (!key.startsWith(PREFIX)) {
        continue;
      }
      const section = key.slice(PREFIX.length);
      const text = this.#state.get<unknown>(key);
      if (SECTION_NAME.test(section) && !section.endsWith('.bad') &&
          typeof text === 'string') {
        sections[section] = text;
      }
    }
    return sections;
  }

  /**
   * Is told each section that `keep` keeps, except a set-aside one. Each tab
   * listens, so that its page loads what the other tabs wrote before it merges
   * its own changes. Returns what takes the listener away.
   */
  onKept(listener: SettingListener): () => void {
    this.#listeners.add(listener);
    return () => this.#listeners.delete(listener);
  }

  /**
   * Keeps the text of a section that a page sent, or removes the section if
   * the text is null. What is not a section of a profile is dropped: the page
   * is not trusted to write any other entry. Gives whether it was kept.
   * `from` is the tab that sent it. The listeners get it back, so that a tab
   * does not tell its own page.
   */
  keep(section: unknown, text: unknown, from?: unknown): boolean {
    if (typeof section !== 'string' || !SECTION_NAME.test(section)) {
      return false;
    }
    if (text !== null &&
        (typeof text !== 'string' ||
         new TextEncoder().encode(text).length > MOST_BYTES)) {
      return false;
    }
    void this.#state.update(PREFIX + section, text ?? undefined);
    if (!section.endsWith('.bad')) {
      for (const listener of [...this.#listeners]) {
        listener(section, text as string|null, from);
      }
    }
    return true;
  }
}
