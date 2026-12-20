// The browser's side of BrowserRemote and RemoteFilePicker: the page's
// window.ivRemote, which carries the messages of an engine that a host runs,
// and lists the host's files. It all runs on the main thread, where the app
// calls it; from another thread it is called there. globalThis is that
// thread's window.
addToLibrary({
  // The BrowserRemote that is told what arrives, or 0 for none.
  $ivRemoteListener: {context: 0},

  // Callable from any thread.
  ivWebRemoteOffered__proxy: 'sync',
  ivWebRemoteOffered__sig: 'i',
  ivWebRemoteOffered: () => {
    const remote = globalThis.ivRemote;
    return typeof remote?.send === 'function' &&
        typeof remote?.onReceive === 'function' &&
        typeof remote?.onClose === 'function' ? 1 : 0;
  },

  ivWebRemoteListen__proxy: 'sync',
  ivWebRemoteListen__sig: 'vp',
  ivWebRemoteListen__deps: ['$ivRemoteListener', '$stringToNewUTF8', 'malloc', 'free',
                            'ivWebRemoteReceived', 'ivWebRemoteClosed'],
  ivWebRemoteListen: (context) => {
    ivRemoteListener.context = context;
    const remote = globalThis.ivRemote;
    remote.onReceive((message) => {
      if (!ivRemoteListener.context) return;
      const bytes = message instanceof Uint8Array ? message : new Uint8Array(message);
      const target = _malloc(Math.max(bytes.length, 1));
      // Addresses past 2 GB arrive as negative numbers.
      HEAPU8.set(bytes, target >>> 0);
      try {
        _ivWebRemoteReceived(ivRemoteListener.context, target, bytes.length);
      } finally {
        _free(target);
      }
    });
    remote.onClose((why) => {
      if (!ivRemoteListener.context) return;
      const text = stringToNewUTF8(String(why ?? 'the connection was closed'));
      try {
        _ivWebRemoteClosed(ivRemoteListener.context, text);
      } finally {
        _free(text);
      }
    });
  },

  ivWebRemoteForget__proxy: 'sync',
  ivWebRemoteForget__sig: 'v',
  ivWebRemoteForget__deps: ['$ivRemoteListener'],
  ivWebRemoteForget: () => {
    ivRemoteListener.context = 0;
  },

  ivWebRemoteSend__proxy: 'sync',
  ivWebRemoteSend__sig: 'vpi',
  ivWebRemoteSend: (source, length) => {
    // A copy: WebSockets and data channels refuse shared memory.
    const bytes = HEAPU8.slice(source >>> 0, (source >>> 0) + length);
    try {
      globalThis.ivRemote.send(bytes);
    } catch (why) {
      // The page's remote tells of a lost connection through onClose.
      console.error(why);
    }
  },

  ivWebRemoteChoose__proxy: 'sync',
  ivWebRemoteChoose__sig: 'vp',
  ivWebRemoteChoose__deps: ['$stringToNewUTF8', 'free', 'ivWebRemoteChosen',
                            'ivWebRemoteChooseDone'],
  ivWebRemoteChoose: (choice) => {
    Promise.resolve()
        .then(() => globalThis.ivRemote.chooseFiles())
        .catch((why) => {
          console.error(why);
          return [];
        })
        .then((names) => {
          for (const name of names ?? []) {
            const text = stringToNewUTF8(String(name));
            _ivWebRemoteChosen(choice, text);
            _free(text);
          }
          _ivWebRemoteChooseDone(choice);
        });
  },

  // The host's files, besides choosing them: RemoteHostFiles.
  ivWebRemoteOffersList__proxy: 'sync',
  ivWebRemoteOffersList__sig: 'i',
  ivWebRemoteOffersList: () => {
    const remote = globalThis.ivRemote;
    return typeof remote?.list === 'function' &&
        typeof remote?.rootFolder === 'string' ? 1 : 0;
  },

  // Only the value true counts.
  ivWebRemoteOpenFilesAtStart__proxy: 'sync',
  ivWebRemoteOpenFilesAtStart__sig: 'i',
  ivWebRemoteOpenFilesAtStart: () =>
      globalThis.ivRemote?.openFilesAtStart === true ? 1 : 0,

  ivWebRemoteOffersSave__proxy: 'sync',
  ivWebRemoteOffersSave__sig: 'i',
  ivWebRemoteOffersSave: () =>
      typeof globalThis.ivRemote?.save === 'function' ? 1 : 0,

  ivWebRemoteRootFolder__proxy: 'sync',
  ivWebRemoteRootFolder__sig: 'ipi',
  ivWebRemoteRootFolder__deps: ['$lengthBytesUTF8', '$stringToUTF8'],
  ivWebRemoteRootFolder: (buffer, capacity) => {
    const folder = globalThis.ivRemote?.rootFolder;
    if (typeof folder !== 'string') return -1;
    const length = lengthBytesUTF8(folder);
    if (length < capacity) stringToUTF8(folder, buffer, capacity);
    return length;
  },

  ivWebRemoteList__proxy: 'sync',
  ivWebRemoteList__sig: 'vpp',
  ivWebRemoteList__deps: ['$UTF8ToString', '$stringToNewUTF8', 'free',
                          'ivWebRemoteListed', 'ivWebRemoteListDone'],
  ivWebRemoteList: (listing, folderText) => {
    const folder = UTF8ToString(folderText);
    Promise.resolve()
        .then(() => globalThis.ivRemote.list(folder))
        .then((entries) => {
          if (!Array.isArray(entries)) throw new Error('the host gave no list');
          for (const entry of entries) {
            const text = stringToNewUTF8(String(entry.name));
            _ivWebRemoteListed(listing, text, entry.folder ? 1 : 0,
                               Number(entry.size) || 0);
            _free(text);
          }
          _ivWebRemoteListDone(listing, 0);
        })
        .catch((why) => {
          const text = stringToNewUTF8(String((why && why.message) || why));
          _ivWebRemoteListDone(listing, text);
          _free(text);
        });
  },

  ivWebRemoteSave__proxy: 'sync',
  ivWebRemoteSave__sig: 'vppip',
  ivWebRemoteSave__deps: ['$UTF8ToString', '$stringToNewUTF8', 'free',
                          'ivWebRemoteSaveDone'],
  ivWebRemoteSave: (saving, namesAt, count, fileNameText) => {
    // Read now: the caller's memory is its own once this returns.
    const names = [];
    for (let i = 0; i < count; ++i) {
      names.push(UTF8ToString(HEAPU32[(namesAt >>> 2) + i]));
    }
    const fileName = UTF8ToString(fileNameText);
    Promise.resolve()
        .then(() => globalThis.ivRemote.save(names, fileName))
        .then(() => _ivWebRemoteSaveDone(saving, 0))
        .catch((why) => {
          const text = stringToNewUTF8(String((why && why.message) || why));
          _ivWebRemoteSaveDone(saving, text);
          _free(text);
        });
  },
});
