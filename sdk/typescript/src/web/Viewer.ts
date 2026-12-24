import * as flatbuffers from 'flatbuffers';

import {FrameKind} from '../FrameKind.js';
import * as view from '../generated/fb/iv/logcat/view/fb.js';
import createClientModule, {type ClientModule, type ClientModulePort} from '../generated/iv_client.js';

import {withSlashes} from './Paths.js';

/** One of the things a UI asks for: a table of view.fbs that says what. */
export type Intent = NonNullable<view.IntentT['body']>;

/** A part of the state, as view.fbs has it. */
export type Section = view.FilesSection|view.FiltersSection|view.LogSection|
    view.SearchSection|view.StreamSection|view.BookmarksSection|
    view.NoticesSection|view.UserColorsSection;

/** The .wasm of the module: its bytes, or where to fetch them. */
export type WasmSource = URL|string|ArrayBuffer|Uint8Array;

/**
 * What a Viewer is given. The extension, or a web page, implements it. None of
 * these may call the viewer before it returns.
 */
export interface ViewerHost {
  /** On to the program. */
  send(kind: FrameKind, bytes: Uint8Array): void;
  /** Files the user picks. Empty if the choice was given up. */
  chooseFiles(): Promise<string[]>;
  /** Where to save. Undefined if the choice was given up. */
  chooseSaveFile(suggestedName: string): Promise<string|undefined>;
  /** Copies a file of the program's machine, and gives the bytes written. */
  copyFile(source: string, destination: string): Promise<number>;
  setClipboard(text: string): void;
  /**
   * Keeps the text of a settings section, in TOML, or forgets the section if
   * the text is null. A section named `<name>.bad` is text of `<name>` that
   * the app could not read. Called after a change of a setting, when it has
   * been still for 0.5 s, and when the viewer is let go. A host that does not
   * keep settings leaves this out.
   */
  setting?(section: string, text: string|null): void;
}

/** What `Viewer.create` is told. */
export interface ViewerOptions {
  /** Whether the program streams from devices. */
  streams: boolean;
  /**
   * The text of each settings section the host has, by section name, as it
   * was last given to `ViewerHost.setting`. The app reads all of it as it
   * starts.
   */
  settings?: Readonly<Record<string, string>>;
}

/** The identifier of view.fbs. */
const IDENTIFIER = 'IVVW';

/** The number of each intent in view.fbs, by the class that holds it. */
const BODY_OF = new Map<Function, view.IntentBody>();
for (const [name, value] of Object.entries(view.IntentBody)) {
  if (typeof value === 'number' && value !== view.IntentBody.NONE) {
    const made = (view as unknown as Record<string, Function>)[`${name}T`];
    BODY_OF.set(made, value as view.IntentBody);
  }
}

const SECTIONS: Record<
    Exclude<view.Section, view.Section.NONE>, new () => Section> = {
  [view.Section.FilesSection]: view.FilesSection,
  [view.Section.FiltersSection]: view.FiltersSection,
  [view.Section.LogSection]: view.LogSection,
  [view.Section.SearchSection]: view.SearchSection,
  [view.Section.StreamSection]: view.StreamSection,
  [view.Section.BookmarksSection]: view.BookmarksSection,
  [view.Section.NoticesSection]: view.NoticesSection,
  [view.Section.UserColorsSection]: view.UserColorsSection,
};

function sectionOf(bytes: Uint8Array): {type: view.Section; section: Section} {
  const state = view.State.getRootAsState(new flatbuffers.ByteBuffer(bytes));
  const type = state.sectionType() as Exclude<view.Section, view.Section.NONE>;
  const section = state.section(new SECTIONS[type]()) as Section;
  return {type, section};
}

/** The app, in WebAssembly: intents in, sections of its state out. */
export class Viewer {
  /** Loads the module and starts the app. */
  static async create(
      wasm: WasmSource, host: ViewerHost,
      options: ViewerOptions): Promise<Viewer> {
    let bytes: ArrayBuffer|Uint8Array;
    if (typeof wasm === 'string' || wasm instanceof URL) {
      const answer = await fetch(wasm);
      if (!answer.ok) {
        throw new Error(`cannot fetch ${String(wasm)}: ${answer.status}`);
      }
      bytes = await answer.arrayBuffer();
    } else {
      bytes = wasm;
    }
    const viewer = new Viewer(host);
    await viewer.#start(bytes, options);
    return viewer;
  }

  readonly #host: ViewerHost;
  readonly #listeners = new Set<(section: Section) => void>();
  /** The newest bytes of each section, for a listener that comes later. */
  readonly #latest = new Map<view.Section, Uint8Array>();
  #module!: ClientModule;
  #client = 0;
  #depth = 0;  // calls into the module under way
  #pumpQueued = false;
  #disposed = false;
  /** Writes the settings that have waited for 0.5 s. */
  #settingsTimer: ReturnType<typeof setInterval>|undefined;

  private constructor(host: ViewerHost) {
    this.#host = host;
  }

  /** Asks the app for something. */
  send(intent: Intent): void {
    const body = BODY_OF.get(intent.constructor);
    if (body === undefined) {
      throw new TypeError('not an intent of view.fbs');
    }
    const asked = intent instanceof view.OpenPathsT ?
        new view.OpenPathsT(intent.paths.map(withSlashes), intent.arrange) :
        intent;
    const builder = new flatbuffers.Builder(256);
    builder.finish(new view.IntentT(body, asked).pack(builder), IDENTIFIER);
    this.#withBytes(builder.asUint8Array(), (pointer, size) => {
      this.#module._ivClientIntent(this.#client, pointer, size);
    });
  }

  /**
   * Is told each section as it changes, and at once the newest of each. Returns
   * what takes the listener away.
   */
  onState(listener: (section: Section) => void): () => void {
    this.#listeners.add(listener);
    for (const type of [...this.#latest.keys()].sort((a, b) => a - b)) {
      this.#tell(listener, sectionOf(this.#latest.get(type)!).section);
    }
    return () => {
      this.#listeners.delete(listener);
    };
  }

  /** A message from the program. */
  received(kind: FrameKind, bytes: Uint8Array): void {
    this.#withBytes(bytes, (pointer, size) => {
      this.#module._ivClientReceived(this.#client, kind, pointer, size);
    });
  }

  /** The program is gone. */
  closed(why: string): void {
    this.#withText(why, (pointer) => {
      this.#module._ivClientClosed(this.#client, pointer);
    });
  }

  /**
   * Gives the host the settings that wait for it, at once. The app does so
   * itself 0.5 s after a change. Call this when the page is hidden or closed.
   */
  flushSettings(): void {
    this.#call(() => this.#module._ivClientFlush(this.#client));
  }

  /**
   * Another viewer of the same settings kept a section: its text, or null if
   * it removed the section. The app loads it before it writes that section, and
   * puts its own changes on top. So a change of another viewer is not undone.
   * The app does not show the new values before it starts again.
   */
  settingStored(section: string, text: string|null): void {
    const bytes = new TextEncoder().encode(`${section}\0${text ?? ''}`);
    this.#withBytes(bytes, (pointer, size) => {
      this.#module._ivClientSettingStored(
          this.#client, pointer, size, text === null ? 0 : 1);
    });
  }

  /** Lets the app go. Nothing is told or asked after. */
  dispose(): void {
    if (this.#disposed) {
      return;
    }
    clearInterval(this.#settingsTimer);
    this.#disposed = true;
    this.#listeners.clear();
    if (this.#depth === 0) {
      this.#module._ivClientFree(this.#client);
    }
  }

  async #start(wasm: ArrayBuffer|Uint8Array, options: ViewerOptions):
      Promise<void> {
    this.#module = await createClientModule(
        {wasmBinary: wasm, ivPort: this.#port()});
    const settings = Object.entries(options.settings ?? {})
                         .map(([section, text]) => `${section}\0${text}\0`)
                         .join('');
    this.#withBytes(new TextEncoder().encode(settings), (pointer, size) => {
      this.#client = this.#module._ivClientNew(
          options.streams ? 1 : 0, pointer, size);
    });
    this.#settingsTimer = setInterval(() => {
      this.#call(() => this.#module._ivClientTick(this.#client));
    }, 500);
    // A page that waits for this timer alone would never end, as in a test.
    (this.#settingsTimer as unknown as {unref?: () => void}).unref?.();
  }

  /** What the module calls. An error here must not pass through its frames. */
  #port(): ClientModulePort {
    const guarded = (run: () => void) => {
      try {
        run();
      } catch (error) {
        queueMicrotask(() => {
          throw error;
        });
      }
    };
    return {
      state: (bytes) => guarded(() => this.#state(bytes)),
      toProgram: (kind, bytes) =>
          guarded(() => this.#host.send(kind as FrameKind, bytes)),
      schedulePump: () => this.#schedulePump(),
      chooseFiles: (request) => {
        void Promise.resolve()
            .then(() => this.#host.chooseFiles())
            .catch(() => [])
            .then((paths) => this.#filesChosen(request, paths));
      },
      chooseSaveFile: (request, suggestedName) => {
        void Promise.resolve()
            .then(() => this.#host.chooseSaveFile(suggestedName))
            .catch(() => undefined)
            .then((path) => this.#fileNamed(request, path));
      },
      copyFile: (request, source, destination) => {
        void Promise.resolve()
            .then(() => this.#host.copyFile(source, destination))
            .then(
                (bytes) => this.#fileCopied(request, bytes, undefined),
                (error: unknown) => this.#fileCopied(
                    request, 0,
                    error instanceof Error ? error.message : String(error)));
      },
      setClipboard: (bytes) => guarded(
          () => this.#host.setClipboard(new TextDecoder().decode(bytes))),
      setting: (section, bytes) => guarded(
          () => this.#host.setting?.(
              section, bytes === null ? null : new TextDecoder().decode(bytes))),
    };
  }

  #state(bytes: Uint8Array): void {
    const {type, section} = sectionOf(bytes);
    this.#latest.set(type, bytes);
    for (const listener of this.#listeners) {
      this.#tell(listener, section);
    }
  }

  #tell(listener: (section: Section) => void, section: Section): void {
    try {
      listener(section);
    } catch (error) {
      queueMicrotask(() => {
        throw error;
      });
    }
  }

  /** The app's next step, in a later task, once however often it is asked. */
  #schedulePump(): void {
    if (this.#pumpQueued) {
      return;
    }
    this.#pumpQueued = true;
    setTimeout(() => {
      this.#pumpQueued = false;
      this.#call(() => this.#module._ivClientPump(this.#client));
    }, 0);
  }

  #filesChosen(request: number, paths: string[]): void {
    const text = paths.map((path) => `${withSlashes(path)}\0`).join('');
    this.#withBytes(new TextEncoder().encode(text), (pointer, size) => {
      this.#module._ivClientFilesChosen(this.#client, request, pointer, size);
    });
  }

  #fileNamed(request: number, path: string|undefined): void {
    if (path === undefined) {
      this.#call(() => {
        this.#module._ivClientFileNamed(this.#client, request, 0);
      });
      return;
    }
    this.#withText(withSlashes(path), (pointer) => {
      this.#module._ivClientFileNamed(this.#client, request, pointer);
    });
  }

  #fileCopied(request: number, bytes: number, error: string|undefined): void {
    if (error === undefined) {
      this.#call(() => {
        this.#module._ivClientFileCopied(this.#client, request, 0, bytes);
      });
      return;
    }
    this.#withText(error, (pointer) => {
      this.#module._ivClientFileCopied(this.#client, request, pointer, bytes);
    });
  }

  /** Every call into the module goes through here. */
  #call(run: () => void): void {
    if (this.#disposed) {
      return;
    }
    ++this.#depth;
    try {
      run();
    } finally {
      --this.#depth;
      // A listener may dispose from within a call, which ends first.
      if (this.#disposed && this.#depth === 0) {
        this.#module._ivClientFree(this.#client);
      }
    }
  }

  /** Gives the module a copy of the bytes for the length of one call. */
  #withBytes(
      bytes: Uint8Array, run: (pointer: number, size: number) => void): void {
    this.#call(() => {
      const pointer = this.#module._malloc(bytes.length || 1) >>> 0;
      try {
        // Read after malloc, which may have grown the memory.
        this.#module.HEAPU8.set(bytes, pointer);
        run(pointer, bytes.length);
      } finally {
        this.#module._free(pointer);
      }
    });
  }

  #withText(text: string, run: (pointer: number) => void): void {
    this.#withBytes(new TextEncoder().encode(`${text}\0`), run);
  }
}
