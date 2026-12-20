// The page of a tab, under a content security policy that lets it run its
// script, compile its WebAssembly and fetch the extension's own files.

import {randomBytes} from 'node:crypto';

import * as vscode from 'vscode';

import type {ViewConfig} from '../core/Protocol.js';

/** The folder the build puts the page's files in. */
export function viewRoot(extension: vscode.Uri): vscode.Uri {
  return vscode.Uri.joinPath(extension, 'dist');
}

/** JSON that may sit in a script element. */
function inScript(value: unknown): string {
  return JSON.stringify(value).replaceAll('<', '\\u003c');
}

export function viewerHtml(
    webview: vscode.Webview, extension: vscode.Uri, stream: boolean,
    settings: Record<string, string>): string {
  const root = viewRoot(extension);
  const file = (name: string) =>
      webview.asWebviewUri(vscode.Uri.joinPath(root, name)).toString();
  const nonce = randomBytes(16).toString('base64');
  const source = webview.cspSource;
  const config: ViewConfig = {wasmUri: file('iv_client.wasm'), stream, settings};
  const policy = [
    `default-src 'none'`,
    `script-src ${source} 'nonce-${nonce}' 'wasm-unsafe-eval'`,
    `style-src ${source}`,
    `font-src ${source}`,
    `img-src ${source} data:`,
    `connect-src ${source}`,
  ].join('; ');
  return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="${policy};">
<meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="stylesheet" href="${file('codicons/codicon.css')}">
<link rel="stylesheet" href="${file('viewer.css')}">
<script type="application/json" id="config">${inScript(config)}</script>
<script type="module" nonce="${nonce}" src="${file('webview.js')}"></script>
</head>
<body></body>
</html>`;
}
