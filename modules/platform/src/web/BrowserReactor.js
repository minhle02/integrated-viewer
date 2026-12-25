// The browser's side of BrowserReactor: channels through the page's
// window.ivAdbHost that never wait. It all runs on the main thread, where the
// loop runs, and tells the reactor of each event with a call back into it.
// globalThis is that thread's window.
addToLibrary({
  // Each channel by "owner:local": {reactor, stream, closed, paused, resume,
  // writes, waiting, abort}. reactor is the address of its BrowserReactor. stream is a promise of the host's stream. writes is the
  // chain of the writes, and waiting how many of them are not done.
  $ivReactorChannels: new Map(),

  $ivReactorKey: (owner, local) => `${owner}:${local}`,

  // The timer of each reactor's wakeAt, by the reactor's address. Not
  // emscripten_set_timeout: its clear keeps the runtime alive for good.
  $ivReactorTimers: new Map(),

  // Ends a channel for good: nothing of it reaches the reactor after this.
  $ivReactorDrop__deps: ['$ivReactorChannels', '$ivReactorKey'],
  $ivReactorDrop: (owner, local) => {
    const key = ivReactorKey(owner, local);
    const entry = ivReactorChannels.get(key);
    if (!entry) return;
    ivReactorChannels.delete(key);
    entry.closed = true;
    entry.abort.abort();
    entry.resume?.();
    entry.stream.then((stream) => {
      try {
        stream.close();
      } catch (why) {
        console.error(why);
      }
    }, () => {});
  },

  // Tells the reactor that the channel failed or ended, and drops it.
  $ivReactorLose__deps: ['$ivReactorChannels', '$ivReactorKey', '$ivReactorDrop',
                         '$stringToNewUTF8', 'free', 'ivWebReactorClosed'],
  $ivReactorLose: (reactor, owner, local, why) => {
    const entry = ivReactorChannels.get(ivReactorKey(owner, local));
    if (!entry || entry.closed) return;
    ivReactorDrop(owner, local);
    const text = why === null ? 0 :
        stringToNewUTF8(String(why?.message || why || 'the connection failed'));
    try {
      _ivWebReactorClosed(reactor, owner, local, text);
    } finally {
      if (text) _free(text);
    }
  },

  // Reads one chunk at a time while the channel is open and not paused.
  $ivReactorPump__deps: ['$ivReactorLose', 'malloc', 'free', 'ivWebReactorReceived'],
  $ivReactorPump: async (reactor, owner, local, entry, stream) => {
    while (!entry.closed) {
      if (entry.paused) {
        await new Promise((resolve) => {
          entry.resume = resolve;
        });
        entry.resume = null;
        continue;
      }
      let chunk;
      try {
        chunk = await stream.read({signal: entry.abort.signal});
      } catch (why) {
        ivReactorLose(reactor, owner, local, why);
        return;
      }
      if (entry.closed) return;
      if (chunk === null) {
        ivReactorLose(reactor, owner, local, null);
        return;
      }
      if (chunk.length === 0) continue;
      const target = _malloc(chunk.length);
      // Addresses past 2 GB arrive as negative numbers.
      HEAPU8.set(chunk, target >>> 0);
      try {
        _ivWebReactorReceived(reactor, owner, local, target, chunk.length);
      } finally {
        _free(target);
      }
    }
  },

  ivWebReactorOpen__deps: ['$ivReactorChannels', '$ivReactorKey', '$ivReactorLose',
                           '$ivReactorPump', 'ivWebReactorOpened'],
  ivWebReactorOpen: (reactor, owner, local, patienceMs) => {
    const abort = new AbortController();
    const timer = setTimeout(
        () => abort.abort(new Error('the host did not answer')), patienceMs);
    const stream = Promise.resolve()
        .then(() => globalThis.ivAdbHost.open({signal: abort.signal}))
        .finally(() => clearTimeout(timer));
    const entry = {
      reactor, stream, closed: false, paused: false, resume: null, abort,
      writes: stream, waiting: 0,
    };
    ivReactorChannels.set(ivReactorKey(owner, local), entry);
    stream.then(
        (opened) => {
          if (entry.closed) return;
          _ivWebReactorOpened(reactor, owner, local);
          ivReactorPump(reactor, owner, local, entry, opened);
        },
        (why) => ivReactorLose(reactor, owner, local, why));
  },

  ivWebReactorSend__deps: ['$ivReactorChannels', '$ivReactorKey', '$ivReactorLose',
                           'ivWebReactorSent'],
  ivWebReactorSend: (reactor, owner, local, source, length, patienceMs) => {
    const entry = ivReactorChannels.get(ivReactorKey(owner, local));
    if (!entry) return;
    // A copy: WebSockets and data channels refuse shared memory.
    const bytes = HEAPU8.slice(source >>> 0, (source >>> 0) + length);
    entry.waiting += 1;
    entry.writes = entry.writes.then((stream) => {
      if (entry.closed) return stream;
      let timer = null;
      const late = new Promise((_, reject) => {
        timer = setTimeout(
            () => reject(new Error('the host did not take the data in time')),
            patienceMs);
      });
      return Promise.race([stream.write(bytes), late])
          .finally(() => clearTimeout(timer))
          .then(() => {
            entry.waiting -= 1;
            if (!entry.closed && entry.waiting === 0) {
              _ivWebReactorSent(reactor, owner, local);
            }
            return stream;
          });
    });
    entry.writes.catch((why) => ivReactorLose(reactor, owner, local, why));
  },

  ivWebReactorPause__deps: ['$ivReactorChannels', '$ivReactorKey'],
  ivWebReactorPause: (owner, local, paused) => {
    const entry = ivReactorChannels.get(ivReactorKey(owner, local));
    if (!entry) return;
    entry.paused = paused !== 0;
    if (!entry.paused) entry.resume?.();
  },

  ivWebReactorClose__deps: ['$ivReactorDrop'],
  ivWebReactorClose: (owner, local) => ivReactorDrop(owner, local),

  // Calls the reactor back after delayMs, in place of the call that was asked
  // for before. A negative delay only clears that call.
  ivWebReactorWakeAt__deps: ['$ivReactorTimers', '$callUserCallback',
                             'ivWebReactorTimerFired'],
  ivWebReactorWakeAt: (reactor, delayMs) => {
    clearTimeout(ivReactorTimers.get(reactor));
    ivReactorTimers.delete(reactor);
    if (delayMs < 0) return;
    ivReactorTimers.set(reactor, setTimeout(() => {
      ivReactorTimers.delete(reactor);
      callUserCallback(() => _ivWebReactorTimerFired(reactor));
    }, delayMs));
  },

  // The reactor ends: its channels close, and it hears of none of them again.
  ivWebReactorForget__deps: ['$ivReactorChannels', '$ivReactorDrop',
                             '$ivReactorTimers'],
  ivWebReactorForget: (reactor) => {
    clearTimeout(ivReactorTimers.get(reactor));
    ivReactorTimers.delete(reactor);
    const keys = [];
    for (const [key, entry] of ivReactorChannels) {
      if (entry.reactor === reactor) keys.push(key);
    }
    for (const key of keys) {
      const [owner, local] = key.split(':').map(Number);
      ivReactorDrop(owner, local);
    }
  },
});
