// The browser's side of PageTitle. It runs on the main thread.
addToLibrary({
  ivWebPageTitle__deps: ['$stringToNewUTF8'],
  ivWebPageTitle: () => {
    const remote = globalThis.ivRemote?.title;
    if (typeof remote === 'string') return stringToNewUTF8(remote);
    const title = globalThis.ivTitle;
    if (typeof title === 'string') return stringToNewUTF8(title);
    return 0;
  },
});
