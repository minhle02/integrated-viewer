// Stands in for the browser's Worker, on the main thread, for BrowserWorker.
// The fake runs no script: the test speaks for the Worker. What the app does
// to the Worker goes into a log of lines, which a test reads whole:
//   new                    a Worker was made
//   first ARGS ASSETS      its first message: the args and the asset URLs
//   post TEXT              a message of bytes, as text
//   end                    the message null: the end of the input
//   terminate              the app ended it
addToLibrary({
  $ivTestWorker: {log: [], last: null, refuse: false},

  ivTestAddWorker__proxy: 'sync',
  ivTestAddWorker__deps: ['$ivTestWorker'],
  ivTestAddWorker: (refuse) => {
    ivTestWorker.log = [];
    ivTestWorker.last = null;
    ivTestWorker.refuse = refuse !== 0;
    Module['ivPluginUrls'] = {'/user-plugins/p0': 'https://site/plugin/'};
    globalThis.Worker = class {
      constructor(url) {
        if (ivTestWorker.refuse) throw new Error('no Workers here');
        this.url = url;
        this.first = true;
        ivTestWorker.last = this;
        ivTestWorker.log.push('new');
      }
      postMessage(data) {
        if (this.first) {
          this.first = false;
          const assets = Object.entries(data.assets)
              .map(([path, url]) => `${path}=${url}`).join(',');
          ivTestWorker.log.push(`first ${data.args.join(',')} ${assets}`);
        } else if (data === null) {
          ivTestWorker.log.push('end');
        } else {
          ivTestWorker.log.push(
              'post ' + new TextDecoder().decode(new Uint8Array(data)));
        }
      }
      terminate() {
        ivTestWorker.log.push('terminate');
      }
    };
  },

  // The Worker posts a message: text (kind 0), bytes of the text (1), an
  // error line (2), its close() (3), or an error that it does not catch (4).
  ivTestWorkerSays__proxy: 'sync',
  ivTestWorkerSays__deps: ['$ivTestWorker', '$UTF8ToString'],
  ivTestWorkerSays: (kind, text) => {
    const worker = ivTestWorker.last;
    const value = UTF8ToString(text);
    if (kind === 4) {
      worker.onerror({message: value, preventDefault: () => {}});
      return;
    }
    const data = [value, new TextEncoder().encode(value).buffer,
                  {ivError: value}, {ivEnd: 0}][kind];
    worker.onmessage({data});
  },

  ivTestWorkerLog__proxy: 'sync',
  ivTestWorkerLog__deps: ['$ivTestWorker', '$stringToUTF8'],
  ivTestWorkerLog: (target, size) => {
    stringToUTF8(ivTestWorker.log.join('\n'), target, size);
  },
});
