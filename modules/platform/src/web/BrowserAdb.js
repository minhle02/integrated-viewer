// Whether the page's host offers devices: the window.ivAdbHost that
// BrowserReactor opens its channels on. globalThis is the window.
addToLibrary({
  // Callable from any thread.
  ivWebAdbOffered__proxy: 'sync',
  ivWebAdbOffered__sig: 'i',
  ivWebAdbOffered: () => typeof globalThis.ivAdbHost?.open === 'function' ? 1 : 0,
});
