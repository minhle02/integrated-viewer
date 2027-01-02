// The browser's side of BrowserSharedMirror: the calls to the page's
// window.ivMirrorHost, and its news. Its contract is in
// apps/web-common/server/src/IvMirrorHost.ts. It all runs on the main thread.
// The pictures are shown by BrowserVideo.js.
addToLibrary({
  // By the address of each BrowserSharedMirror: run, the mirror that was asked
  // for last, and listing, the list of displays that was. A run has the video
  // that it shows on, mirror, which the host gave, and timer. News of an old
  // run or an old listing is dropped.
  $ivShared: new Map(),

  $ivSharedOf__deps: ['$ivShared'],
  $ivSharedOf: (owner) => {
    let entry = ivShared.get(owner);
    if (!entry) {
      entry = {run: null, listing: null};
      ivShared.set(owner, entry);
    }
    return entry;
  },

  $ivSharedText: (why, fallback) => String(why?.message || why || fallback),

  // Calls back with a text that C++ copies.
  $ivSharedWith__deps: ['$stringToNewUTF8', 'free'],
  $ivSharedWith: (text, call) => {
    const at = stringToNewUTF8(text);
    try {
      call(at);
    } finally {
      _free(at);
    }
  },

  // Ends the run, with no news of it. The host hears of it, unless it ended
  // the run itself.
  $ivSharedEnd__deps: ['$ivVideoSetTrack', '$ivVideoSetLive'],
  $ivSharedEnd: (entry, tellHost) => {
    const run = entry.run;
    if (!run) return;
    entry.run = null;
    clearTimeout(run.timer);
    ivVideoSetTrack(run.video, null);
    ivVideoSetLive(run.video, false);
    if (!tellHost) return;
    try {
      run.mirror?.close();
    } catch (why) {
      console.error(why);
    }
  },

  $ivSharedUnlist: (entry) => {
    const listing = entry.listing;
    if (!listing) return;
    entry.listing = null;
    clearTimeout(listing.timer);
    listing.abort.abort();
  },

  // 1: there is a host. 2: it is also the default.
  ivWebSharedOffer: () => {
    const host = globalThis.ivMirrorHost;
    if (typeof host?.open !== 'function' || typeof host?.displays !== 'function') return 0;
    return host.isDefault === true ? 2 : 1;
  },

  // Made with malloc. Null if the host has no title.
  ivWebSharedTitle__deps: ['$stringToNewUTF8'],
  ivWebSharedTitle: () => {
    const title = globalThis.ivMirrorHost?.title;
    return typeof title === 'string' && title ? stringToNewUTF8(title) : 0;
  },

  ivWebSharedStart__deps: [
    '$ivSharedOf', '$ivSharedEnd', '$ivSharedText', '$ivSharedWith', '$ivVideoOf',
    '$ivVideoSetLive', '$ivVideoSetTrack', '$UTF8ToString', 'malloc', 'free',
    'ivWebSharedStarted', 'ivWebSharedSized', 'ivWebSharedPacket', 'ivWebSharedStopped',
  ],
  ivWebSharedStart: (owner, videoOwner, serial, displayId, limit) => {
    const entry = ivSharedOf(owner);
    ivSharedEnd(entry, true);
    const run = {video: ivVideoOf(videoOwner), mirror: null, timer: 0, started: false};
    entry.run = run;
    const isOver = () => entry.run !== run;
    const stop = (why, tellHost) => {
      if (isOver()) return;
      ivSharedEnd(entry, tellHost);
      ivSharedWith(ivSharedText(why, 'The shared mirror ended.'),
                   (text) => _ivWebSharedStopped(owner, text));
    };
    const sizeOf = (from) => {
      const width = Math.trunc(Number(from?.width));
      const height = Math.trunc(Number(from?.height));
      return width > 0 && height > 0 ? {width, height} : null;
    };
    // The last picture of an earlier mirror does not show: the <video> is empty.
    ivVideoSetLive(run.video, true);
    run.timer = setTimeout(
        () => stop(`The shared mirror did not start in ${limit / 1000} s.`, true), limit);
    const events = {
      started: (info) => {
        if (isOver() || run.started) return;
        const size = sizeOf(info);
        if (!size) {
          stop('The shared mirror gave no video size.', true);
          return;
        }
        run.started = true;
        clearTimeout(run.timer);
        ivSharedWith(String(info.deviceName ?? ''),
                     (name) => _ivWebSharedStarted(owner, name, size.width, size.height));
      },
      sized: (info) => {
        const size = sizeOf(info);
        if (!isOver() && size) _ivWebSharedSized(owner, size.width, size.height);
      },
      track: (track) => {
        if (isOver()) return;
        try {
          ivVideoSetLive(run.video, true);
          ivVideoSetTrack(run.video, track);
        } catch (why) {
          stop(why, true);
        }
      },
      packet: (packet) => {
        if (isOver()) return;
        const bytes = packet?.bytes;
        if (!(bytes instanceof Uint8Array)) {
          stop('A packet of the shared mirror has no Uint8Array.', true);
          return;
        }
        ivVideoSetLive(run.video, false);
        const at = _malloc(bytes.length);
        try {
          HEAPU8.set(bytes, at >>> 0);
          _ivWebSharedPacket(owner, at, bytes.length, Number(packet.pts) || 0,
                             packet.isKeyFrame ? 1 : 0);
        } finally {
          _free(at);
        }
      },
      // The state of the link. Nothing shows it yet.
      link: () => {},
      stopped: (reason) => stop(reason, false),
    };
    try {
      const mirror = globalThis.ivMirrorHost.open(
          {serial: UTF8ToString(serial), displayId}, events);
      if (isOver()) {
        mirror?.close?.();  // the host ended it before it gave it
      } else if (typeof mirror?.send !== 'function' || typeof mirror?.close !== 'function') {
        stop('window.ivMirrorHost.open gave no mirror.', false);
      } else {
        run.mirror = mirror;
      }
    } catch (why) {
      stop(why, false);
    }
  },

  ivWebSharedStop__deps: ['$ivSharedOf', '$ivSharedEnd'],
  ivWebSharedStop: (owner) => ivSharedEnd(ivSharedOf(owner), true),

  // The BrowserSharedMirror goes.
  ivWebSharedForget__deps: ['$ivShared', '$ivSharedOf', '$ivSharedEnd', '$ivSharedUnlist'],
  ivWebSharedForget: (owner) => {
    const entry = ivSharedOf(owner);
    ivSharedEnd(entry, true);
    ivSharedUnlist(entry);
    ivShared.delete(owner);
  },

  // Gives one input to the host. An error of the host ends nothing.
  $ivSharedSend__deps: ['$ivSharedOf'],
  $ivSharedSend: (owner, input) => {
    try {
      ivSharedOf(owner).run?.mirror?.send(input);
    } catch (why) {
      console.error(why);
    }
  },

  // The actions are numbered as in ControlMessage.h.
  ivWebSharedTouch__deps: ['$ivSharedSend'],
  ivWebSharedTouch: (owner, action, pointerId, x, y, videoWidth, videoHeight) =>
      ivSharedSend(owner, {type: 'touch', action: ['down', 'up', 'move'][action], pointerId,
                           x, y, videoWidth, videoHeight}),

  ivWebSharedScroll__deps: ['$ivSharedSend'],
  ivWebSharedScroll: (owner, x, y, videoWidth, videoHeight, dx, dy, buttons) =>
      ivSharedSend(owner, {type: 'scroll', x, y, videoWidth, videoHeight, dx, dy, buttons}),

  ivWebSharedKey__deps: ['$ivSharedSend'],
  ivWebSharedKey: (owner, action, keycode, repeat, meta) =>
      ivSharedSend(owner, {type: 'key', action: ['down', 'up'][action], keycode, repeat, meta}),

  ivWebSharedText__deps: ['$ivSharedSend', '$UTF8ToString'],
  ivWebSharedText: (owner, text) =>
      ivSharedSend(owner, {type: 'text', text: UTF8ToString(text)}),

  ivWebSharedBack__deps: ['$ivSharedSend'],
  ivWebSharedBack: (owner, action) =>
      ivSharedSend(owner, {type: 'backOrScreenOn', action: ['down', 'up'][action]}),

  ivWebSharedList__deps: [
    '$ivSharedOf', '$ivSharedUnlist', '$ivSharedText', '$ivSharedWith', '$UTF8ToString',
    'ivWebSharedDisplay', 'ivWebSharedListed',
  ],
  ivWebSharedList: (owner, serial, limit) => {
    const entry = ivSharedOf(owner);
    ivSharedUnlist(entry);
    const listing = {abort: new AbortController(), timer: 0};
    entry.listing = listing;
    const fail = (why) => {
      if (entry.listing !== listing) return;
      ivSharedUnlist(entry);
      ivSharedWith(ivSharedText(why, 'The displays are not known.'),
                   (text) => _ivWebSharedListed(owner, text));
    };
    listing.timer = setTimeout(
        () => fail(`The displays did not come in ${limit / 1000} s.`), limit);
    const name = UTF8ToString(serial);
    // In a promise, so that a host that throws is as one that rejects.
    Promise.resolve()
        .then(() => globalThis.ivMirrorHost.displays(name, {signal: listing.abort.signal}))
        .then((displays) => {
          if (entry.listing !== listing) return;
          const known = Array.from(displays).filter(
              (one) => Number.isInteger(one?.id) && one.id >= 0);
          entry.listing = null;
          clearTimeout(listing.timer);
          for (const one of known) {
            ivSharedWith(String(one.device ?? ''), (device) => _ivWebSharedDisplay(
                owner, one.id, Math.max(0, Math.trunc(Number(one.width) || 0)),
                Math.max(0, Math.trunc(Number(one.height) || 0)), device));
          }
          _ivWebSharedListed(owner, 0);
        })
        .catch(fail);
  },
});
