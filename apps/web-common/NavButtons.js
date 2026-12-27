// The buttons that a site adds to the navigation bar of the integrated viewer.
//
//   const remove = ivNav.addButton({icon: 'house', title: 'Home'}, () => {
//     location.href = '/';
//   });
//
// `icon` is the name of a Lucide icon, such as 'house' or 'volume-2'. `title`
// is the text under the icon, and in the tooltip. The function runs on each
// click. `remove()` takes the button away again.
//
// This script runs before the viewer starts, so host.js may add its buttons
// while it loads: the viewer shows them when it starts. The viewer reads this
// object through list(), version(), watch() and press().
(function (global) {
  'use strict';

  const buttons = new Map();  // id -> {icon, title, onClick}, in order added
  const watchers = new Set();
  let nextId = 1;
  let version = 0;

  const changed = () => {
    version += 1;
    for (const watcher of [...watchers]) {
      try {
        watcher();
      } catch (why) {
        console.error('ivNav: a watcher failed.', why);
      }
    }
  };

  global.ivNav = {
    // Adds a button at the end of the bar. Throws a TypeError for a spec that
    // is not text, or a click that is not a function. Gives the function that
    // removes the button: calling it again does nothing.
    addButton(spec, onClick) {
      if (!spec || typeof spec.icon !== 'string' || typeof spec.title !== 'string') {
        throw new TypeError('ivNav.addButton: spec must be {icon: string, title: string}');
      }
      if (typeof onClick !== 'function') {
        throw new TypeError('ivNav.addButton: onClick must be a function');
      }
      const id = nextId++;
      buttons.set(id, {icon: spec.icon, title: spec.title, onClick});
      changed();
      return () => {
        if (buttons.delete(id)) changed();
      };
    },

    // For the viewer. The buttons, in order: [{id, icon, title}].
    list() {
      return [...buttons].map(([id, button]) => ({id, icon: button.icon, title: button.title}));
    },

    // For the viewer. A number that is new after each change of the list.
    version() {
      return version;
    },

    // For the viewer. Calls fn after each change. Gives the function that stops
    // the calls.
    watch(fn) {
      watchers.add(fn);
      return () => watchers.delete(fn);
    },

    // For the viewer. Runs the click of a button. An error of the click is
    // logged, and it goes no further.
    press(id) {
      const button = buttons.get(id);
      if (!button) return;
      try {
        Promise.resolve(button.onClick()).catch((why) => {
          console.error('ivNav: the click of "' + button.title + '" failed.', why);
        });
      } catch (why) {
        console.error('ivNav: the click of "' + button.title + '" failed.', why);
      }
    },
  };
})(globalThis);
