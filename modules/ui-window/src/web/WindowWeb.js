// The browser's side of WindowWeb.cpp.
addToLibrary({
  ivWebIsMac: () => (/Mac|iPhone|iPad/.test(navigator.platform) ? 1 : 0),

  ivWebWriteClipboard__deps: ['$UTF8ToString'],
  ivWebWriteClipboard: (text) => {
    navigator.clipboard.writeText(UTF8ToString(text))
        .catch((error) => console.error(error));
  },

  ivWebListenForPaste__deps: [
    '$stringToNewUTF8', 'free', 'ivWebPasted', 'ivWebPasteShortcut'],
  ivWebListenForPaste: (windowId) => {
    const isMac = /Mac|iPhone|iPad/.test(navigator.platform);
    const pageTarget = (target) =>
        target === Module.canvas || target === document ||
        target === document.body || target === document.documentElement;
    const pasteKeys = new Set();
    // SDL cancels every key pressed with Ctrl, and a cancelled Ctrl+V gives no
    // paste event. So SDL does not see the keys that paste. The paste event
    // gives the app the key that pastes instead, and so it comes from every
    // way to paste, such as the clipboard history of Windows.
    window.addEventListener('keydown', (event) => {
      const primaryPaste = event.code === 'KeyV' && !event.altKey &&
          (isMac ? event.metaKey && !event.ctrlKey
                 : event.ctrlKey && !event.metaKey);
      const insertPaste = event.code === 'Insert' && event.shiftKey &&
          !event.ctrlKey && !event.altKey && !event.metaKey;
      if ((!primaryPaste && !insertPaste) || !pageTarget(event.target)) return;
      pasteKeys.add(event.code);
      event.stopImmediatePropagation();
    }, true);
    window.addEventListener('keyup', (event) => {
      if (!pasteKeys.delete(event.code)) return;
      event.stopImmediatePropagation();
    }, true);
    window.addEventListener('blur', () => { pasteKeys.clear(); });
    document.addEventListener('paste', (event) => {
      if (!pageTarget(event.target)) return;
      const text =
          event.clipboardData && event.clipboardData.getData('text/plain');
      if (!text) return;
      const copy = stringToNewUTF8(text);
      _ivWebPasted(copy);
      _free(copy);
      _ivWebPasteShortcut(windowId);
      event.preventDefault();
    });
  },
});
