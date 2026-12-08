// The browser's side of BrowserDownload. It all runs on the main thread.
addToLibrary({
  ivWebDownload__deps: ['$UTF8ToString', '$stringToNewUTF8', 'free', 'ivWebDownloaded'],
  ivWebDownload: (folderText, nameText, downloadText, download) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    const downloadName = UTF8ToString(downloadText);
    const start = async () => {
      let directory = await navigator.storage.getDirectory();
      for (const part of folder.split('/')) {
        if (part) directory = await directory.getDirectoryHandle(part);
      }
      // A closed file, which is read as a File without being copied.
      const file = await (await directory.getFileHandle(name)).getFile();
      const url = URL.createObjectURL(file);
      const link = document.createElement('a');
      link.href = url;
      link.download = downloadName;
      link.style.display = 'none';
      document.body.appendChild(link);
      link.click();
      link.remove();
      // The browser has the transfer now. The address is let go after a while,
      // when it has surely begun.
      setTimeout(() => URL.revokeObjectURL(url), 60000);
    };
    start().then(
        () => _ivWebDownloaded(download, 0),
        (why) => {
          const text = stringToNewUTF8(String((why && why.message) || why));
          _ivWebDownloaded(download, text);
          _free(text);
        });
  },
});
