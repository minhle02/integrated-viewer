// What a tab's webview and the extension say to each other over postMessage.
// Both sides import this file, so it imports nothing but types.

import type {FrameKind} from 'ivlogcat/web';

/** A table of the tab, as view.fbs numbers them: 0 the log, 1 the results. */
export type Panel = 0|1;

/** A device the quick pick offers. Only a ready one streams. */
export interface DeviceChoice {
  serial: string;
  status: 'ready'|'offline'|'unauthorized'|'other';
}

/** What the webview asks of the extension, and is answered. */
export type Ask =
    | {kind: 'chooseFiles'}
    | {kind: 'chooseSaveFile'; suggestedName: string}
    | {kind: 'copyFile'; source: string; destination: string}
    | {kind: 'chooseDevice'; devices: DeviceChoice[]};

/** What the tree and the status bar show of a tab. */
export interface TabSummary {
  files: string[];
  phase: 'closed'|'loading'|'loaded'|'failed';
  lines: number;
  stream?: {serial: string; file: string; running: boolean};
}

/** From the webview to the extension. */
export type FromView =
    | {type: 'ready'}
    | {type: 'frame'; kind: FrameKind; bytes: Uint8Array}
    | {type: 'ask'; id: number; ask: Ask}
    | {type: 'clipboard'; text: string}
    | {type: 'summary'; summary: TabSummary}
    | {type: 'timings'; text: string};

/**
 * What the extension may ask of a tab. Plain data: an object of view.fbs does
 * not survive postMessage. The webview turns each into intents.
 */
export type TabCommand =
    | {kind: 'openPaths'; paths: string[]; arrange: boolean}
    | {kind: 'closeFiles'}
    | {kind: 'arrangeFiles'}
    | {kind: 'focusSearch'}
    | {kind: 'copy'; panel?: Panel}  // none: the table that has the focus
    | {kind: 'bookmarkRow'; panel: Panel; row: number}
    | {kind: 'chooseDevice'}
    | {kind: 'streamStop'}
    | {kind: 'saveCapture'}
    | {kind: 'timings'};

/** From the extension to the webview. */
export type ToView =
    | {type: 'frame'; kind: FrameKind; bytes: Uint8Array}
    | {type: 'closed'; why: string}
    | {type: 'answer'; id: number; value?: unknown; error?: string}
    | {type: 'command'; command: TabCommand};

/** What the page is given when it is made, in a JSON element of its HTML. */
export interface ViewConfig {
  wasmUri: string;
  /** A tab of a device's stream, which asks for a device by itself. */
  stream: boolean;
}
