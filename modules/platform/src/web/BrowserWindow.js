// The browser's side of BrowserWindow. It all runs on the main thread.
addToLibrary({
  ivWebOpenPage__deps: ['$UTF8ToString'],
  ivWebOpenPage: (fragmentText) => {
    const address = new URL(window.location.href);
    address.hash = UTF8ToString(fragmentText);
    // A blocked pop-up gives null. 'noopener' would give null as well, so the
    // new tab is cut off from this one by hand.
    const opened = window.open(address.href, '_blank');
    if (!opened) return 0;
    try {
      opened.opener = null;
    } catch (e) {
      // Some browsers do not allow it; the tab still opened.
    }
    return 1;
  },
  ivWebTakeFragment__deps: ['$UTF8ToString', '$stringToNewUTF8'],
  ivWebTakeFragment: (keyText) => {
    const prefix = '#' + UTF8ToString(keyText) + '=';
    const hash = window.location.hash;
    if (!hash.startsWith(prefix)) return 0;
    // The address without its fragment, kept in the history as it is.
    const address = new URL(window.location.href);
    address.hash = '';
    window.history.replaceState(window.history.state, '', address.href);
    // The fragment is given as the address has it: still percent-encoded.
    return stringToNewUTF8(hash.slice(prefix.length));
  },
});
