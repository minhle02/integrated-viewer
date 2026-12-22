// The browser's side of WindowWeb.cpp.
addToLibrary({
  ivWebIsMac: () => (/Mac|iPhone|iPad/.test(navigator.platform) ? 1 : 0),

  ivWebWriteClipboard__deps: ['$UTF8ToString'],
  ivWebWriteClipboard: (text) => {
    navigator.clipboard.writeText(UTF8ToString(text))
        .catch((error) => console.error(error));
  },

  ivWebListenForPaste__deps: ['$stringToNewUTF8', 'free', 'ivWebPasted'],
  ivWebListenForPaste: () => {
    // SDL cancels every key pressed with Ctrl, and a cancelled Ctrl+V gives no
    // paste event. This runs before SDL does, and takes the cancel from this
    // one event, so the browser still pastes.
    window.addEventListener('keydown', (event) => {
      if ((event.ctrlKey || event.metaKey) && event.code === 'KeyV') {
        event.preventDefault = () => {};
      }
    }, true);
    document.addEventListener('paste', (event) => {
      const text = event.clipboardData && event.clipboardData.getData('text/plain');
      if (!text) return;
      const copy = stringToNewUTF8(text);
      _ivWebPasted(copy);
      _free(copy);
    });
  },
});
