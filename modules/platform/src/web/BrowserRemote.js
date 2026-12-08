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
});
