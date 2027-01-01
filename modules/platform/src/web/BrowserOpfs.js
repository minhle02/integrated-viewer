// The browser's side of OpfsTempFileStore and OpfsCacheStore. It all runs on
// the store's thread.
addToLibrary({
  // The files being written, by "folder/name": {handle, size}.
  $ivOpfsWriters: {},
  // The locks held, by number: the handles that hold them.
  $ivOpfsLocks: {next: 0, held: {}},

  // A folder, given as "a/b/c" from the root.
  $ivOpfsFolder: async (folder, create) => {
    let directory = await navigator.storage.getDirectory();
    for (const part of folder.split('/')) {
      if (part) directory = await directory.getDirectoryHandle(part, {create});
    }
    return directory;
  },

  // Whether an error says another handle holds the file. Chrome says
  // NoModificationAllowedError, and Safari says InvalidStateError.
  $ivOpfsIsHeld: (why) =>
    why.name === 'NoModificationAllowedError' || why.name === 'InvalidStateError',

  // Whether a lock file is free: it is when a handle on it can be had.
  $ivOpfsLockIsFree__deps: ['$ivOpfsIsHeld'],
  $ivOpfsLockIsFree: async (directory, name) => {
    let handle;
    try {
      handle = await (await directory.getFileHandle(name, {create: true}))
          .createSyncAccessHandle();
    } catch (why) {
      if (ivOpfsIsHeld(why)) return false;
      throw why;
    }
    handle.close();
    return true;
  },

  // Answers the call with what i_work resolves to.
  $ivOpfsAnswer__deps: ['$ivSucceed', '$ivFail'],
  $ivOpfsAnswer: (context, value, error, work) => {
    new Promise((resolve) => resolve(work())).then(
        (result) => ivSucceed(context, value, result),
        (why) => ivFail(context, value, error, why));
  },

  ivWebOpfsCreate__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsCreate: (folderText, nameText, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const directory = await ivOpfsFolder(folder, true);
      try {
        await directory.getFileHandle(name);
        return -1;  // taken
      } catch (why) {
        if (why.name !== 'NotFoundError') throw why;
      }
      const file = await directory.getFileHandle(name, {create: true});
      try {
        const handle = await file.createSyncAccessHandle();
        ivOpfsWriters[`${folder}/${name}`] = {handle, size: 0};
      } catch (why) {
        await directory.removeEntry(name);
        throw why;
      }
      return 0;
    });
  },

  ivWebOpfsAppend__deps: ['$ivOpfsWriters', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsAppend: (folderText, nameText, source, length, context, value, error) => {
    const path = `${UTF8ToString(folderText)}/${UTF8ToString(nameText)}`;
    ivOpfsAnswer(context, value, error, () => {
      const writer = ivOpfsWriters[path];
      if (!writer) throw new Error('the file is not open');
      // A copy, as not every browser writes from shared memory. Addresses past
      // 2 GB arrive as negative numbers.
      const bytes = HEAPU8.slice(source >>> 0, (source >>> 0) + length);
      let done = 0;
      while (done < bytes.length) {
        const count = writer.handle.write(bytes.subarray(done), {at: writer.size});
        if (!(count > 0)) throw new Error('there is no room left');
        done += count;
        writer.size += count;
      }
      writer.handle.flush();
      return 0;
    });
  },

  ivWebOpfsClose__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsClose: (folderText, nameText, remove, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const writer = ivOpfsWriters[`${folder}/${name}`];
      if (!writer) return 0;
      delete ivOpfsWriters[`${folder}/${name}`];
      writer.handle.close();
      if (remove) await (await ivOpfsFolder(folder, false)).removeEntry(name);
      return 0;
    });
  },

  ivWebOpfsSize__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsSize: (folderText, nameText, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const writer = ivOpfsWriters[`${folder}/${name}`];
      if (writer) return writer.size;
      try {
        const directory = await ivOpfsFolder(folder, false);
        return (await (await directory.getFileHandle(name)).getFile()).size;
      } catch (why) {
        if (why.name === 'NotFoundError') return -1;
        throw why;
      }
    });
  },

  ivWebOpfsRead__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsRead: (folderText, nameText, offset, target, length, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      // A file being written is read through its handle, and any other as a
      // File, which locks nothing. Both go through a plain buffer, as not every
      // browser reads into shared memory.
      const writer = ivOpfsWriters[`${folder}/${name}`];
      let bytes;
      if (writer) {
        bytes = new Uint8Array(length);
        bytes = bytes.subarray(0, writer.handle.read(bytes, {at: offset}));
      } else {
        const directory = await ivOpfsFolder(folder, false);
        const file = await (await directory.getFileHandle(name)).getFile();
        bytes = new Uint8Array(await file.slice(offset, offset + length).arrayBuffer());
      }
      HEAPU8.set(bytes, target >>> 0);
      return bytes.length;
    });
  },

  ivWebOpfsList__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString', '$stringToNewUTF8', 'free', 'ivWebOpfsListed'],
  ivWebOpfsList: (folderText, list, context, value, error) => {
    const folder = UTF8ToString(folderText);
    ivOpfsAnswer(context, value, error, async () => {
      let directory;
      try {
        directory = await ivOpfsFolder(folder, false);
      } catch (why) {
        if (why.name === 'NotFoundError') return 0;  // no file was made yet
        throw why;
      }
      for await (const [name, entry] of directory.entries()) {
        if (entry.kind !== 'file') continue;
        let written;
        let size;
        try {
          const file = await entry.getFile();
          written = file.lastModified;
          size = file.size;
        } catch (why) {
          console.warn(why);  // it is left for a later start
          continue;
        }
        // A file this page is writing is as long as its writer says.
        const writer = ivOpfsWriters[`${folder}/${name}`];
        if (writer) size = writer.size;
        const text = stringToNewUTF8(name);
        _ivWebOpfsListed(list, text, written, size);
        _free(text);
      }
      return 0;
    });
  },

  ivWebOpfsIsWritten__deps: ['$ivOpfsIsHeld', '$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsIsWritten: (folderText, nameText, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      // 1 if a writer holds it, here or in another tab, 0 if not, and -1 if it
      // is not there. Only a writer holds a sync access handle on a capture, so
      // failing to get one means it is written.
      if (ivOpfsWriters[`${folder}/${name}`]) return 1;
      let file;
      try {
        file = await (await ivOpfsFolder(folder, false)).getFileHandle(name);
      } catch (why) {
        if (why.name === 'NotFoundError') return -1;
        throw why;
      }
      let handle;
      try {
        handle = await file.createSyncAccessHandle();
      } catch (why) {
        if (ivOpfsIsHeld(why)) return 1;
        throw why;
      }
      handle.close();
      return 0;
    });
  },

  ivWebOpfsRemove__deps: ['$ivOpfsIsHeld', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsRemove: (folderText, nameText, isFolder, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      // 0 if it was removed, 1 if it is held open, such as by another tab, and
      // 2 if it was not there.
      try {
        await (await ivOpfsFolder(folder, false)).removeEntry(name, {recursive: !!isFolder});
      } catch (why) {
        if (ivOpfsIsHeld(why)) return 1;
        if (why.name === 'NotFoundError') return 2;
        throw why;
      }
      return 0;
    });
  },

  ivWebOpfsMakeFolder__deps: ['$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsMakeFolder: (folderText, nameText, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const directory = await ivOpfsFolder(folder, true);
      try {
        await directory.getDirectoryHandle(name);
        return -1;  // there already
      } catch (why) {
        if (why.name !== 'NotFoundError') throw why;
      }
      await directory.getDirectoryHandle(name, {create: true});
      return 0;
    });
  },

  ivWebOpfsListFolders__deps: ['$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString', '$stringToNewUTF8', 'free', 'ivWebOpfsListed'],
  ivWebOpfsListFolders: (folderText, list, context, value, error) => {
    const folder = UTF8ToString(folderText);
    ivOpfsAnswer(context, value, error, async () => {
      let directory;
      try {
        directory = await ivOpfsFolder(folder, false);
      } catch (why) {
        if (why.name === 'NotFoundError') return 0;  // none was made yet
        throw why;
      }
      for await (const [name, entry] of directory.entries()) {
        if (entry.kind !== 'directory') continue;
        const text = stringToNewUTF8(name);
        _ivWebOpfsListed(list, text, 0, 0);
        _free(text);
      }
      return 0;
    });
  },

  ivWebOpfsOpenAppend__deps: ['$ivOpfsWriters', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsOpenAppend: (folderText, nameText, keep, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const path = `${folder}/${name}`;
      if (ivOpfsWriters[path]) throw new Error('the file is open already');
      const directory = await ivOpfsFolder(folder, true);
      const handle = await (await directory.getFileHandle(name, {create: true}))
          .createSyncAccessHandle();
      let size = handle.getSize();
      if (size > keep) {
        handle.truncate(keep);
        handle.flush();
        size = keep;
      }
      ivOpfsWriters[path] = {handle, size};
      return size;
    });
  },

  ivWebOpfsLock__deps: ['$ivOpfsIsHeld', '$ivOpfsLocks', '$ivOpfsFolder', '$ivOpfsAnswer', '$UTF8ToString'],
  ivWebOpfsLock: (folderText, nameText, context, value, error) => {
    const folder = UTF8ToString(folderText);
    const name = UTF8ToString(nameText);
    ivOpfsAnswer(context, value, error, async () => {
      const directory = await ivOpfsFolder(folder, true);
      let handle;
      try {
        handle = await (await directory.getFileHandle(name, {create: true}))
            .createSyncAccessHandle();
      } catch (why) {
        if (ivOpfsIsHeld(why)) return -1;  // held
        throw why;
      }
      const number = ivOpfsLocks.next++;
      ivOpfsLocks.held[number] = handle;
      return number;
    });
  },

  ivWebOpfsUnlock__deps: ['$ivOpfsLocks', '$ivOpfsAnswer'],
  ivWebOpfsUnlock: (number, context, value, error) => {
    ivOpfsAnswer(context, value, error, () => {
      const handle = ivOpfsLocks.held[number];
      delete ivOpfsLocks.held[number];
      if (handle) handle.close();
      return 0;
    });
  },

  ivWebOpfsRemoveCaches__deps: ['$ivOpfsFolder', '$ivOpfsAnswer', '$ivOpfsLockIsFree', '$UTF8ToString'],
  ivWebOpfsRemoveCaches: (rootText, context, value, error) => {
    const root = UTF8ToString(rootText);
    ivOpfsAnswer(context, value, error, async () => {
      // Removes the caches in a folder of them, but those in use.
      const removeIn = async (directory) => {
        for await (const [name, entry] of directory.entries()) {
          if (entry.kind !== 'directory') continue;
          try {
            if (!(await ivOpfsLockIsFree(entry, 'writer.lock'))) continue;
            await directory.removeEntry(name, {recursive: true});
          } catch (why) {
            console.warn(why);  // it is left for a later start
          }
        }
      };
      let directory;
      try {
        directory = await ivOpfsFolder(root, false);
      } catch (why) {
        if (why.name === 'NotFoundError') return 0;  // there is none
        throw why;
      }
      for await (const [, entry] of directory.entries()) {
        if (entry.kind === 'directory') await removeIn(entry);
      }
      return 0;
    });
  },
});
