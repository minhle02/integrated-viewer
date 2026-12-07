// A private file system in memory, for Node, which has none. It has 4 MB of
// room, so that running out can be tried. Each thread has its own, which
// serves, as a store's work is all done on one.
addToLibrary({
  $ivFakeOpfs__postset: 'ivFakeOpfs();',
  $ivFakeOpfs: () => {
    const failure = (name) => Object.assign(new Error(name), {name});
    let room = 4 * 1024 * 1024;

    class File {
      kind = 'file';
      bytes = new Uint8Array(0);
      modified = Date.now();
      held = false;

      async getFile() {
        const blob = new Blob([this.bytes.slice()]);
        return {
          size: this.bytes.length,
          lastModified: this.modified,
          slice: (from, to) => blob.slice(from, to),
        };
      }

      async createSyncAccessHandle() {
        if (this.held) throw failure('NoModificationAllowedError');
        this.held = true;
        return {
          write: (source, {at}) => {
            const grows = Math.max(0, at + source.length - this.bytes.length);
            const count = source.length - Math.max(0, grows - room);
            const next = new Uint8Array(Math.max(this.bytes.length, at + count));
            next.set(this.bytes);
            next.set(source.subarray(0, count), at);
            room -= next.length - this.bytes.length;
            this.bytes = next;
            this.modified = Date.now();
            return count;
          },
          read: (target, {at}) => {
            const part = this.bytes.subarray(at, at + target.length);
            target.set(part);
            return part.length;
          },
          getSize: () => this.bytes.length,
          truncate: (size) => {
            room += Math.max(0, this.bytes.length - size);
            this.bytes = this.bytes.slice(0, size);
            this.modified = Date.now();
          },
          flush: () => {},
          close: () => {
            this.held = false;
          },
        };
      }
    }

    class Directory {
      kind = 'directory';
      children = new Map();

      child(name, create, Kind) {
        let found = this.children.get(name);
        if (!found) {
          if (!create) throw failure('NotFoundError');
          found = new Kind();
          this.children.set(name, found);
        }
        return found;
      }

      async getDirectoryHandle(name, {create} = {}) {
        return this.child(name, create, Directory);
      }

      async getFileHandle(name, {create} = {}) {
        return this.child(name, create, File);
      }

      // Whether a file under it is held open.
      get held() {
        return [...this.children.values()].some((child) => child.held);
      }

      async removeEntry(name, {recursive} = {}) {
        const found = this.child(name, false);
        if (found.held) throw failure('NoModificationAllowedError');
        if (found.kind === 'directory' && found.children.size > 0 && !recursive) {
          throw failure('InvalidModificationError');
        }
        this.children.delete(name);
      }

      async* entries() {
        yield* [...this.children];
      }
    }

    const root = new Directory();
    Object.defineProperty(globalThis.navigator, 'storage', {
      configurable: true,
      value: {getDirectory: async () => root},
    });
  },

  // Referring to this puts the fake in place, on every thread.
  ivTestUseFakeOpfs__deps: ['$ivFakeOpfs'],
  ivTestUseFakeOpfs: () => {},
});
