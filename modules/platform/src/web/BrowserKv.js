// The browser's side of BrowserKvBackend: the page's localStorage. It all runs
// on the main thread, which has it; from another thread the call is made there.
addToLibrary({
  // Runs i_work, which gives a number. A localStorage that the browser blocks
  // throws, and so does one that is full: that is -2.
  $ivKvTry: (work, onError) => {
    try {
      return work();
    } catch (why) {
      onError?.(why);
      return -2;
    }
  },

  // Writes the text as UTF-8 with a 0, if it all fits. Gives the length.
  $ivKvPut__deps: ['$lengthBytesUTF8', '$stringToUTF8'],
  $ivKvPut: (text, buffer, capacity) => {
    const length = lengthBytesUTF8(text);
    if (length < capacity) stringToUTF8(text, buffer, capacity);
    return length;
  },

  ivWebKvList__proxy: 'sync',
  ivWebKvList__sig: 'ippi',
  ivWebKvList__deps: ['$ivKvTry', '$ivKvPut', '$UTF8ToString'],
  ivWebKvList: (prefixText, buffer, capacity) => ivKvTry(() => {
    const prefix = UTF8ToString(prefixText);
    let names = '';
    for (let index = 0; index < localStorage.length; ++index) {
      const key = localStorage.key(index);
      if (key !== null && key.startsWith(prefix)) {
        names += key.slice(prefix.length) + '\n';
      }
    }
    return ivKvPut(names, buffer, capacity);
  }),

  ivWebKvGet__proxy: 'sync',
  ivWebKvGet__sig: 'ippi',
  ivWebKvGet__deps: ['$ivKvTry', '$ivKvPut', '$UTF8ToString'],
  ivWebKvGet: (keyText, buffer, capacity) => ivKvTry(() => {
    const text = localStorage.getItem(UTF8ToString(keyText));
    return text === null ? -1 : ivKvPut(text, buffer, capacity);
  }),

  ivWebKvSet__proxy: 'sync',
  ivWebKvSet__sig: 'ippipi',
  ivWebKvSet__deps: ['$ivKvTry', '$UTF8ToString', '$stringToUTF8'],
  ivWebKvSet: (keyText, text, length, error, errorCapacity) => ivKvTry(
      () => {
        localStorage.setItem(UTF8ToString(keyText), UTF8ToString(text, length));
        return 0;
      },
      (why) => stringToUTF8(String(why?.name || why?.message || 'failed'), error,
                            errorCapacity)),

  ivWebKvMove__proxy: 'sync',
  ivWebKvMove__sig: 'ipp',
  ivWebKvMove__deps: ['$ivKvTry', '$UTF8ToString'],
  ivWebKvMove: (fromText, toText) => ivKvTry(() => {
    const from = UTF8ToString(fromText);
    const text = localStorage.getItem(from);
    if (text === null) return -1;
    localStorage.setItem(UTF8ToString(toText), text);
    localStorage.removeItem(from);
    return 0;
  }),
});
