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
    document.addEventListener('paste', (event) => {
      const text = event.clipboardData && event.clipboardData.getData('text/plain');
      if (!text) return;
      const copy = stringToNewUTF8(text);
      _ivWebPasted(copy);
      _free(copy);
    });
  },
});
