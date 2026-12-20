// A localStorage for Node, which has none that the tests could use. It is on
// the main thread, where a page's is: the calls of the tests go there. It has
// room for 5000 characters of keys and values, as a browser's has room for a
// few million, so that running out can be tried.
addToLibrary({
  $ivFakeStorage__postset: 'ivFakeStorage();',
  $ivFakeStorage: () => {
    const entries = new Map();
    let room = 5000;
    const size = () =>
        [...entries].reduce((sum, [key, text]) => sum + key.length + text.length, 0);
    Object.defineProperty(globalThis, 'localStorage', {
      configurable: true,
      value: {
        get length() {
          return entries.size;
        },
        key: (index) => [...entries.keys()][index] ?? null,
        getItem: (key) => entries.get(key) ?? null,
        setItem: (key, text) => {
          const old = (entries.get(key) ?? '').length + (entries.has(key) ? key.length : 0);
          if (size() - old + key.length + text.length > room) {
            throw Object.assign(new Error('full'), {name: 'QuotaExceededError'});
          }
          entries.set(key, String(text));
        },
        removeItem: (key) => {
          entries.delete(key);
        },
      },
    });
    let real = null;  // the storage, while it is blocked
    globalThis.ivTestStorageBlock = (blocked) => {
      if (blocked) {
        if (real) return;
        real = globalThis.localStorage;
        Object.defineProperty(globalThis, 'localStorage', {
          configurable: true,
          get() {
            throw Object.assign(new Error('blocked'), {name: 'SecurityError'});
          },
        });
      } else if (real) {
        Object.defineProperty(globalThis, 'localStorage', {
          configurable: true,
          value: real,
        });
        real = null;
      }
    };
    globalThis.ivTestStorageEntries = entries;
  },

  // Referring to these puts the fake in place. They run on the main thread.
  ivTestStorageClear__proxy: 'sync',
  ivTestStorageClear__sig: 'v',
  ivTestStorageClear__deps: ['$ivFakeStorage'],
  ivTestStorageClear: () => {
    globalThis.ivTestStorageEntries.clear();
  },

  // Sets an entry with no limit on its size, as another tab or version may have.
  ivTestStoragePut__proxy: 'sync',
  ivTestStoragePut__sig: 'vpp',
  ivTestStoragePut__deps: ['$ivFakeStorage', '$UTF8ToString'],
  ivTestStoragePut: (keyText, valueText) => {
    globalThis.ivTestStorageEntries.set(UTF8ToString(keyText), UTF8ToString(valueText));
  },

  ivTestStorageHas__proxy: 'sync',
  ivTestStorageHas__sig: 'ip',
  ivTestStorageHas__deps: ['$ivFakeStorage', '$UTF8ToString'],
  ivTestStorageHas: (keyText) =>
      globalThis.ivTestStorageEntries.has(UTF8ToString(keyText)) ? 1 : 0,

  ivTestStorageBlock__proxy: 'sync',
  ivTestStorageBlock__sig: 'vi',
  ivTestStorageBlock__deps: ['$ivFakeStorage'],
  ivTestStorageBlock: (blocked) => globalThis.ivTestStorageBlock(blocked !== 0),
});
