/**
 * ivlogcat/web: the app, for a webview or a browser. `view` holds the types of
 * view.fbs: the intents to send and the sections of the state.
 */

export * as view from '../generated/fb/iv/logcat/view/fb.js';
export {FrameKind} from '../FrameKind.js';
export {Viewer, type Intent, type Section, type ViewerHost, type ViewerOptions, type WasmSource} from './Viewer.js';
