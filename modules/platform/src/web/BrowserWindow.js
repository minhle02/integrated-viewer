// The browser's side of BrowserWindow. It all runs on the main thread.
addToLibrary({
  // 1 if a new tab opened with the address, and 0 if the browser refused.
  $ivOpenTab: (address) => {
    // A blocked pop-up gives null. 'noopener' would give null as well, so the
    // new tab is cut off from this one by hand.
    const opened = window.open(address, '_blank');
    if (!opened) return 0;
    try {
      opened.opener = null;
    } catch (e) {
      // Some browsers do not allow it; the tab still opened.
    }
    return 1;
  },
  ivWebOpenUrl__deps: ['$UTF8ToString', '$ivOpenTab'],
  ivWebOpenUrl: (url) => ivOpenTab(UTF8ToString(url)),
  ivWebOpenPage__deps: ['$UTF8ToString', '$ivOpenTab'],
  ivWebOpenPage: (fragmentText) => {
    const address = new URL(window.location.href);
    address.hash = UTF8ToString(fragmentText);
    return ivOpenTab(address.href);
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
