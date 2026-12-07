// The browser's side of the bridge file system. It all runs on the main thread.
addToLibrary({
  // Every File the user has picked, by its id. It lives as long as the page.
  $ivFiles: [],

  ivWebPickFiles__deps: ['$ivFiles', '$stringToNewUTF8', 'free', 'ivWebFilePicked', 'ivWebPickDone'],
  ivWebPickFiles: (choice) => {
    // For browsers without showOpenFilePicker, such as Firefox and Safari.
    const pickWithInput = () => new Promise((resolve) => {
      const input = document.createElement('input');
      input.type = 'file';
      input.multiple = true;
      input.addEventListener('change', () => resolve(Array.from(input.files)));
      input.addEventListener('cancel', () => resolve([]));
      input.click();
    });
    // No file types are named, as log names vary.
    const pick = async () => {
      if (!window.showOpenFilePicker) return pickWithInput();
      const handles = await window.showOpenFilePicker({multiple: true});
      return Promise.all(handles.map((handle) => handle.getFile()));
    };
    pick()
        .catch((error) => {
          // AbortError: the user gave the choice up.
          if (error.name !== 'AbortError') console.error(error);
          return [];
        })
        .then((picked) => {
          for (const file of picked) {
            const name = stringToNewUTF8(file.name);
            _ivWebFilePicked(choice, ivFiles.push(file) - 1, name, file.size,
                             file.lastModified);
            _free(name);
          }
          _ivWebPickDone(choice);
        });
  },

  ivWebReadSlice__deps: ['$ivFiles', 'ivWebReadDone'],
  ivWebReadSlice: (id, offset, target, length, context, count) => {
    const file = ivFiles[id];
    if (!file) {
      _ivWebReadDone(context, count, -1);
      return;
    }
    file.slice(offset, offset + length).arrayBuffer().then(
        (bytes) => {
          // Addresses past 2 GB arrive as negative numbers.
          HEAPU8.set(new Uint8Array(bytes), target >>> 0);
          _ivWebReadDone(context, count, bytes.byteLength);
        },
        (error) => {
          console.error(error);
          _ivWebReadDone(context, count, -1);
        });
  },
});
