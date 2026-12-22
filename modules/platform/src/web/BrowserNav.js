// The browser's side of BrowserNav: window.ivNav of apps/integrated-web/
// NavButtons.js. It all runs on the main thread. A page without window.ivNav
// has no buttons.
addToLibrary({
  // The call that stops the calls to the viewer, if there are any.
  $ivNavUnwatch: null,

  ivWebNavAttach__deps: ['$ivNavUnwatch', 'ivWebNavChanged'],
  ivWebNavAttach: (wake) => {
    const nav = globalThis.ivNav;
    if (!nav) return;
    ivNavUnwatch = nav.watch(() => _ivWebNavChanged(wake));
  },

  ivWebNavDetach__deps: ['$ivNavUnwatch'],
  ivWebNavDetach: () => {
    ivNavUnwatch?.();
    ivNavUnwatch = null;
  },

  ivWebNavVersion: () => globalThis.ivNav?.version() ?? 0,

  // Records of id, icon and title, with 0x1f after each and 0x1e after the
  // record, as BrowserNav::parse reads them. The 2 characters are taken out of
  // the texts. 0 if there are no buttons.
  ivWebNavList__deps: ['$stringToNewUTF8'],
  ivWebNavList: () => {
    const buttons = globalThis.ivNav?.list() ?? [];
    if (!buttons.length) return 0;
    const clean = (text) => String(text).replace(/[\x1e\x1f]/g, ' ');
    return stringToNewUTF8(
        buttons.map((b) => `${b.id}\x1f${clean(b.icon)}\x1f${clean(b.title)}\x1f\x1e`).join(''));
  },

  ivWebNavPress: (id) => {
    globalThis.ivNav?.press(id);
  },
});
