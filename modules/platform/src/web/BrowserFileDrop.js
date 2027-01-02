// The browser's side of BrowserFileDrop.cpp. It all runs on the main thread.
addToLibrary({
  // Takes the listeners away, if there are any.
  $ivDropDetach: null,

  ivWebDropAttach__deps: [
    '$ivDropDetach', '$ivFiles', '$stringToNewUTF8', 'free', 'ivWebDragMoved',
    'ivWebDragEnded', 'ivWebDropBegan', 'ivWebDroppedFile',
    'ivWebDroppedFolder', 'ivWebDropDone'],
  ivWebDropAttach: (drop) => {
    const withName = (name, call) => {
      const copy = stringToNewUTF8(name);
      call(copy);
      _free(copy);
    };
    // On the canvas, in the units of the window.
    const placeOf = (event) => {
      const canvas = Module.canvas.getBoundingClientRect();
      return [event.clientX - canvas.left, event.clientY - canvas.top];
    };
    const hasFiles = (event) =>
        Array.from(event.dataTransfer?.types ?? []).includes('Files');
    // Takes a drag from the browser, which would leave the page to show what is
    // dropped, and from SDL, which listens on the canvas and would read each
    // file into memory. A drag without files is left to the page's own
    // elements, such as a text field of the site.
    const take = (event) => {
      if (!hasFiles(event) && event.target !== Module.canvas) return;
      event.preventDefault();
      event.stopImmediatePropagation();
    };
    const over = (event) => {
      take(event);
      if (hasFiles(event)) _ivWebDragMoved(drop, ...placeOf(event));
    };
    const leave = (event) => {
      take(event);
      // Also told between two elements of the page. Only out of the page is
      // there no other element.
      if (!event.relatedTarget) _ivWebDragEnded(drop);
    };
    const dropped = (event) => {
      take(event);
      _ivWebDragEnded(drop);
      if (!hasFiles(event) || !_ivWebDropBegan(drop, ...placeOf(event))) return;
      // The browser gives the items only during this event.
      for (const item of Array.from(event.dataTransfer.items)) {
        if (item.kind !== 'file') continue;
        const entry = item.webkitGetAsEntry?.();
        if (entry?.isDirectory) {
          withName(entry.name, (name) => _ivWebDroppedFolder(drop, name));
          continue;
        }
        const file = item.getAsFile();
        if (!file) continue;
        // The File alone: its bytes are read when the engine asks for them.
        withName(file.name, (name) => _ivWebDroppedFile(
            drop, ivFiles.push(file) - 1, name, file.size, file.lastModified));
      }
      _ivWebDropDone(drop);
    };
    // On the window and on the way down, so before any other listener.
    const listeners = {dragover: over, dragleave: leave, drop: dropped};
    for (const [name, call] of Object.entries(listeners)) {
      window.addEventListener(name, call, {capture: true});
    }
    ivDropDetach = () => {
      for (const [name, call] of Object.entries(listeners)) {
        window.removeEventListener(name, call, {capture: true});
      }
    };
  },

  ivWebDropDetach__deps: ['$ivDropDetach'],
  ivWebDropDetach: () => {
    ivDropDetach?.();
    ivDropDetach = null;
  },
});
