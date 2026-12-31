// The browser's side of BrowserText. It all runs on the main thread.
addToLibrary({
  ivWebPickText__deps: ['$stringToNewUTF8', 'malloc', 'free', 'ivWebTextPicked'],
  ivWebPickText: (done, mostBytes) => {
    const answer = (name, bytes, error) => {
      const nameText = stringToNewUTF8(name);
      const errorText = stringToNewUTF8(error);
      const content = _malloc(bytes.length || 1);
      // Addresses past 2 GB arrive as negative numbers.
      HEAPU8.set(bytes, content >>> 0);
      _ivWebTextPicked(done, nameText, content, bytes.length, errorText);
      _free(content);
      _free(errorText);
      _free(nameText);
    };
    const none = new Uint8Array(0);
    // A browser shows the chooser only soon after a click.
    if (navigator.userActivation && !navigator.userActivation.isActive) {
      setTimeout(() => answer('', none, 'cancelled'), 0);
      return;
    }
    const input = document.createElement('input');
    input.type = 'file';
    input.addEventListener('change', () => {
      const file = input.files[0];
      if (!file) {
        answer('', none, 'cancelled');
      } else if (file.size > mostBytes) {
        answer(file.name, none, 'too large');
      } else {
        file.arrayBuffer().then(
            (bytes) => answer(file.name, new Uint8Array(bytes), ''),
            (error) => {
              console.error(error);
              answer(file.name, none, 'the file cannot be read');
            });
      }
    });
    input.addEventListener('cancel', () => answer('', none, 'cancelled'));
    input.click();
  },

  ivWebDownloadText__deps: ['$UTF8ToString'],
  ivWebDownloadText: (nameText, text, size) => {
    // A copy: a Blob takes no view of shared memory.
    const bytes = new Uint8Array(size);
    bytes.set(HEAPU8.subarray(text >>> 0, (text >>> 0) + size));
    const url = URL.createObjectURL(new Blob([bytes], {type: 'text/plain'}));
    const link = document.createElement('a');
    link.href = url;
    link.download = UTF8ToString(nameText);
    link.style.display = 'none';
    document.body.appendChild(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 60000);
  },

  ivWebReloadPage: () => window.location.reload(),
});
