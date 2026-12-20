// The page of a tab: the app in WebAssembly, the screens that draw it, and the
// bridge to the extension.

import {Viewer} from 'ivlogcat/web';

import type {FromView, ToView, ViewConfig} from '../src/core/Protocol.js';

import {ViewBridge} from './core/ViewBridge.js';
import {Screens} from './Screens.js';

declare function acquireVsCodeApi(): {
  postMessage(message: FromView): void;
  /** Kept by VSCode for the tab, and given back after a reload. */
  setState(state: {paths: string[]}): void;
};

async function start(): Promise<void> {
  const config = JSON.parse(
      document.getElementById('config')?.textContent ?? '{}') as ViewConfig;
  const vscode = acquireVsCodeApi();
  const post = (message: FromView) => vscode.postMessage(message);

  let screens: Screens|undefined;
  const bridge = new ViewBridge(post, (command) => screens?.command(command));
  const viewer = await Viewer.create(config.wasmUri, bridge, {
    streams: config.stream,
    settings: config.settings,
  });
  bridge.attach(viewer);
  // A page that is hidden or closed may not get another turn to write in.
  window.addEventListener('pagehide', () => viewer.flushSettings());
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'hidden') {
      viewer.flushSettings();
    }
  });
  screens = new Screens(document.body, viewer, {
    summary: (summary) => {
      post({type: 'summary', summary});
      // A stream does not come back after a reload.
      vscode.setState({paths: summary.stream ? [] : summary.files});
    },
    timings: (text) => post({type: 'timings', text}),
    ask: (ask) => bridge.ask(ask),
  }, config.stream);
  viewer.onState((section) => screens?.state(section));
  window.addEventListener(
      'message', (event: MessageEvent<ToView>) => bridge.received(event.data));
  post({type: 'ready'});
}

start().catch((error: unknown) => {
  document.body.textContent = `The viewer could not start: ${String(error)}`;
});
