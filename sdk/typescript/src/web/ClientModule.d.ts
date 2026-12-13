// The types of iv_client.js, the module that Emscripten makes of apps/webview.
// The build puts this file beside it, as iv_client.d.ts.

/** What the module calls of JavaScript: see apps/webview/WasmPort.js. */
export interface ClientModulePort {
  state(bytes: Uint8Array): void;
  toProgram(kind: number, bytes: Uint8Array): void;
  schedulePump(): void;
  chooseFiles(request: number): void;
  chooseSaveFile(request: number, suggestedName: string): void;
  copyFile(request: number, source: string, destination: string): void;
  setClipboard(bytes: Uint8Array): void;
}

/** An instance of the module: the functions of apps/webview/Main.cpp. */
export interface ClientModule {
  HEAPU8: Uint8Array;
  _malloc(size: number): number;
  _free(pointer: number): void;
  _ivClientNew(streams: number): number;
  _ivClientFree(client: number): void;
  _ivClientIntent(client: number, bytes: number, size: number): void;
  _ivClientReceived(
      client: number, kind: number, bytes: number, size: number): void;
  _ivClientClosed(client: number, why: number): void;
  _ivClientPump(client: number): void;
  _ivClientFilesChosen(
      client: number, request: number, paths: number, size: number): void;
  _ivClientFileNamed(client: number, request: number, path: number): void;
  _ivClientFileCopied(
      client: number, request: number, error: number, bytes: number): void;
}

export default function createClientModule(options: {
  wasmBinary: ArrayBuffer | Uint8Array;
  ivPort: ClientModulePort;
}): Promise<ClientModule>;
