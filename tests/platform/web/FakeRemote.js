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
    };
  },

  ivTestRemoveRemote__proxy: 'sync',
  ivTestRemoveRemote__sig: 'v',
  ivTestRemoveRemote: () => {
    delete globalThis.ivRemote;
  },
});
