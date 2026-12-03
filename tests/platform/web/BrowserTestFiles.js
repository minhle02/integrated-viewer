// Stands in for the file chooser: puts bytes into the table of picked files, on
// the main thread, where the table is.
addToLibrary({
  ivTestAddFile__deps: ['$ivFiles'],
  ivTestAddFile__proxy: 'sync',
  ivTestAddFile__sig: 'ipi',
  ivTestAddFile: (text, length) =>
      ivFiles.push(new Blob([HEAPU8.slice(text >>> 0, (text >>> 0) + length)])) - 1,
});
