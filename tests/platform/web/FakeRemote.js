// Stands in for a page's window.ivRemote, on the main thread, where the page's
// would be. What is sent comes back reversed, a little later, but a message of
// the one byte 0, which loses the connection. Its host has two files.
addToLibrary({
  ivTestAddRemote__proxy: 'sync',
  ivTestAddRemote__sig: 'v',
  ivTestAddRemote: () => {
    let receive = null;
    let close = null;
    globalThis.ivRemote = {
      send: (bytes) => {
        if (bytes.length === 1 && bytes[0] === 0) {
          setTimeout(() => close?.('the host went away'), 0);
          return;
        }
        const back = Uint8Array.from(bytes).reverse();
        setTimeout(() => receive?.(back), 0);
      },
      onReceive: (handler) => {
        receive = handler;
      },
      onClose: (handler) => {
        close = handler;
      },
      chooseFiles: async () => ['T1/log01', 'T1/로그02'],
      rootFolder: 'T1',
      list: async (folder) => {
        if (folder === 'T1') {
          return [{name: 'T1/log01', folder: false, size: 5000000000},
                  {name: 'T1/로그', folder: true}];
        }
        throw new Error('no folder ' + folder);
      },
      // Refuses with what it was given, so that a test can see it.
      save: async (names, fileName) => {
        if (fileName !== 'ok.log') {
          throw new Error(names.join('|') + ' as ' + fileName);
        }
      },
    };
  },

  // A page whose host offers neither listing nor saving.
  ivTestAddBareRemote__proxy: 'sync',
  ivTestAddBareRemote__sig: 'v',
  ivTestAddBareRemote: () => {
    globalThis.ivRemote = {
      send: () => {},
      onReceive: () => {},
      onClose: () => {},
      chooseFiles: async () => [],
    };
  },

  // Sets window.ivRemote.openFilesAtStart: 0 removes it, 1 is true, 2 is the
  // string "true", 3 is the number 1.
  ivTestSetOpenFilesAtStart__proxy: 'sync',
  ivTestSetOpenFilesAtStart__sig: 'vi',
  ivTestSetOpenFilesAtStart: (mode) => {
    const remote = globalThis.ivRemote;
    if (mode === 0) {
      delete remote.openFilesAtStart;
    } else {
      remote.openFilesAtStart = [undefined, true, 'true', 1][mode];
    }
  },

  ivTestRemoveRemote__proxy: 'sync',
  ivTestRemoveRemote__sig: 'v',
  ivTestRemoveRemote: () => {
    delete globalThis.ivRemote;
  },
});
