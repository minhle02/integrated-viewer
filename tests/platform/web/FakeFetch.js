// A fetch of the tests in place of the network, for BrowserAsset: the files of
// one plugin folder, served from https://site/plugin.
addToLibrary({
  $ivTestFetch: {files: new Map(), statuses: new Map(), urls: []},

  // Serves the folder's files from now on, and names its URL to the page.
  ivTestServeFolder__proxy: 'sync',
  ivTestServeFolder__deps: ['$ivTestFetch', '$UTF8ToString'],
  ivTestServeFolder: (folder) => {
    Module['ivPluginUrls'] = {[UTF8ToString(folder)]: 'https://site/plugin/'};
    ivTestFetch.files.clear();
    ivTestFetch.statuses.clear();
    ivTestFetch.urls = [];
    globalThis.fetch = async (url) => {
      ivTestFetch.urls.push(url);
      const status = ivTestFetch.statuses.get(url) ??
          (ivTestFetch.files.has(url) ? 200 : 404);
      const text = ivTestFetch.files.get(url) ?? '';
      return {
        ok: status === 200,
        status,
        arrayBuffer: async () => new TextEncoder().encode(text).buffer,
      };
    };
  },

  ivTestServeFile__proxy: 'sync',
  ivTestServeFile__deps: ['$ivTestFetch', '$UTF8ToString'],
  ivTestServeFile: (path, text) => {
    ivTestFetch.files.set('https://site/plugin/' + UTF8ToString(path),
                          UTF8ToString(text));
  },

  ivTestServeStatus__proxy: 'sync',
  ivTestServeStatus__deps: ['$ivTestFetch', '$UTF8ToString'],
  ivTestServeStatus: (path, status) => {
    ivTestFetch.statuses.set('https://site/plugin/' + UTF8ToString(path),
                             status);
  },

  // The URLs that were fetched, joined by spaces.
  ivTestFetchedUrls__proxy: 'sync',
  ivTestFetchedUrls__deps: ['$ivTestFetch', '$stringToUTF8'],
  ivTestFetchedUrls: (target, size) => {
    stringToUTF8(ivTestFetch.urls.join(' '), target, size);
  },
});
