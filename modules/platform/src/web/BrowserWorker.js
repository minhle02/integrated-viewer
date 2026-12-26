// The browser's side of BrowserWorker: the helpers of the plugins as Workers
// of the page. A Worker starts from the bytes of its script, with a first line
// that sends its console.error and its close() to the app. Each message of
// the Worker reaches its sink with a call back into the app, on this thread.
addToLibrary({
  // Each Worker by its id: {sink, worker, url}.
  $ivWorkers: {next: 1, runs: new Map()},

  // The first line of each script, so that its lines keep their numbers + 1.
  // A function: a string of a library would be emitted as code.
  $ivWorkerPrelude: () => '(() => { const post = self.postMessage.bind(self); ' +
      'const close = self.close.bind(self); ' +
      'const text = (value) => typeof value === "string" ? value : ' +
      'value instanceof Error ? (value.stack || String(value)) : ' +
      '(() => { try { return JSON.stringify(value); } catch (_) { ' +
      'return String(value); } })(); ' +
      'console.error = (...values) => post({ivError: values.map(text).join(" ")}); ' +
      'self.close = () => { post({ivEnd: 0}); close(); }; })();\n',

  // The strings of a list of count pointers.
  $ivWorkerTexts__deps: ['$UTF8ToString'],
  $ivWorkerTexts: (list, count) => {
    const texts = [];
    for (let index = 0; index < count; ++index) {
      texts.push(UTF8ToString(HEAPU32[(list >>> 0) / 4 + index]));
    }
    return texts;
  },

  // Ends the run: the Worker stops, and its sink hears nothing more.
  $ivWorkerDrop__deps: ['$ivWorkers'],
  $ivWorkerDrop: (id) => {
    const run = ivWorkers.runs.get(id);
    if (!run) return null;
    ivWorkers.runs.delete(id);
    run.worker.terminate();
    URL.revokeObjectURL(run.url);
    return run;
  },

  // Tells the sink of the end, and drops the run.
  $ivWorkerEnd__deps: ['$ivWorkerDrop', '$stringToNewUTF8', 'free',
                       'ivWebWorkerClosed', 'ivWebWorkerFailed',
                       'ivWebWorkerError'],
  $ivWorkerEnd: (id, code, why) => {
    const run = ivWorkerDrop(id);
    if (!run) return;
    if (why === null) {
      _ivWebWorkerClosed(run.sink, code);
      return;
    }
    const text = stringToNewUTF8(String(why));
    try {
      _ivWebWorkerError(run.sink, text);
      _ivWebWorkerFailed(run.sink, text);
    } finally {
      _free(text);
    }
  },

  // One message of the Worker: bytes or text go to the output.
  $ivWorkerMessage__deps: ['$ivWorkers', '$ivWorkerEnd', '$stringToNewUTF8',
                           'malloc', 'free', 'ivWebWorkerOutput',
                           'ivWebWorkerError'],
  $ivWorkerMessage: (id, data) => {
    const run = ivWorkers.runs.get(id);
    if (!run) return;
    if (data !== null && typeof data === 'object' && 'ivError' in data) {
      const text = stringToNewUTF8(String(data.ivError));
      try {
        _ivWebWorkerError(run.sink, text);
      } finally {
        _free(text);
      }
      return;
    }
    if (data !== null && typeof data === 'object' && 'ivEnd' in data) {
      ivWorkerEnd(id, Number(data.ivEnd) | 0, null);
      return;
    }
    let bytes = null;
    if (typeof data === 'string') {
      bytes = new TextEncoder().encode(data);
    } else if (data instanceof ArrayBuffer) {
      bytes = new Uint8Array(data);
    } else if (ArrayBuffer.isView(data)) {
      bytes = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    }
    if (bytes === null) {
      const text = stringToNewUTF8('a message that is not bytes or text');
      try {
        _ivWebWorkerError(run.sink, text);
      } finally {
        _free(text);
      }
      return;
    }
    if (bytes.length === 0) return;
    const target = _malloc(bytes.length);
    if (!target) {
      ivWorkerEnd(id, null, 'no memory for the message of the Worker');
      return;
    }
    HEAPU8.set(bytes, target >>> 0);
    try {
      _ivWebWorkerOutput(run.sink, target, bytes.length);
    } finally {
      _free(target);
    }
  },

  ivWebWorkerStart__proxy: 'sync',
  ivWebWorkerStart__sig: 'ippipippi',
  ivWebWorkerStart__deps: ['$ivWorkers', '$ivWorkerPrelude', '$ivWorkerTexts',
                           '$ivWorkerMessage', '$ivWorkerEnd',
                           '$UTF8ToString'],
  ivWebWorkerStart: (sink, script, length, args, argCount, folder, assets,
                     assetCount) => {
    // A copy: the decoder refuses shared memory.
    const bytes = HEAPU8.slice(script >>> 0, (script >>> 0) + length);
    const code = ivWorkerPrelude() + new TextDecoder().decode(bytes);
    const url = URL.createObjectURL(new Blob([code], {type: 'text/javascript'}));
    let worker;
    try {
      worker = new Worker(url);
    } catch (why) {
      console.warn('A Worker of a plugin did not start', why);
      URL.revokeObjectURL(url);
      return 0;
    }
    const id = ivWorkers.next++;
    ivWorkers.runs.set(id, {sink, worker, url});
    worker.onmessage = (event) => ivWorkerMessage(id, event.data);
    worker.onmessageerror = () => ivWorkerMessage(id, undefined);
    worker.onerror = (event) => {
      event.preventDefault();
      ivWorkerEnd(id, null, event.message || 'the Worker failed');
    };
    const urls = Module['ivPluginUrls'] || {};
    const base = urls[UTF8ToString(folder)];
    const assetUrls = {};
    if (typeof base === 'string') {
      for (const path of ivWorkerTexts(assets, assetCount)) {
        assetUrls[path] = base.replace(/\/+$/, '') + '/' + path;
      }
    }
    worker.postMessage({args: ivWorkerTexts(args, argCount), assets: assetUrls});
    return id;
  },

  ivWebWorkerPost__proxy: 'sync',
  ivWebWorkerPost__sig: 'vipi',
  ivWebWorkerPost__deps: ['$ivWorkers'],
  ivWebWorkerPost: (id, source, length) => {
    const run = ivWorkers.runs.get(id);
    if (!run) return;
    // A copy: a message cannot carry shared memory.
    const bytes = HEAPU8.slice(source >>> 0, (source >>> 0) + length);
    run.worker.postMessage(bytes.buffer, [bytes.buffer]);
  },

  ivWebWorkerEndInput__proxy: 'sync',
  ivWebWorkerEndInput__sig: 'vi',
  ivWebWorkerEndInput__deps: ['$ivWorkers'],
  ivWebWorkerEndInput: (id) => {
    ivWorkers.runs.get(id)?.worker.postMessage(null);
  },

  ivWebWorkerTerminate__proxy: 'sync',
  ivWebWorkerTerminate__sig: 'vi',
  ivWebWorkerTerminate__deps: ['$ivWorkerDrop'],
  ivWebWorkerTerminate: (id) => {
    ivWorkerDrop(id);
  },
});
