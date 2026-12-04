// The browser's side of BrowserTransport: the connections that the page's
// window.ivAdbHost opens. It all runs on the main thread. globalThis is that
// thread's window.
addToLibrary({
  // Each connection by its number: {stream, rest, closed, abort}. rest is what
  // was read and not yet taken, and abort stops the read that waits.
  $ivAdbStreams: [],

  $ivAdbClose__deps: ['$ivAdbStreams'],
  $ivAdbClose: (number) => {
    const entry = ivAdbStreams[number];
    if (!entry || entry.closed) return;
    entry.closed = true;
    entry.rest = null;
    // The host ends a waiting read itself. This is for one that does not.
    entry.abort?.abort();
    try {
      entry.stream.close();
    } catch (why) {
      console.error(why);
    }
  },

  // Callable from any thread.
  ivWebAdbOffered__proxy: 'sync',
  ivWebAdbOffered__sig: 'i',
  ivWebAdbOffered: () => typeof globalThis.ivAdbHost?.open === 'function' ? 1 : 0,

  ivWebAdbOpen__deps: ['$ivAdbStreams', '$ivSucceed', '$ivFail'],
  ivWebAdbOpen: (patienceMs, context, value, error) => {
    const patience = new AbortController();
    const timer = setTimeout(
        () => patience.abort(new Error('the host did not answer')), patienceMs);
    Promise.resolve()
        .then(() => globalThis.ivAdbHost.open({signal: patience.signal}))
        .then(
            (stream) => {
              const entry = {stream, rest: null, closed: false, abort: null};
              ivSucceed(context, value, ivAdbStreams.push(entry) - 1);
            },
            (why) => ivFail(context, value, error, why))
        .finally(() => clearTimeout(timer));
  },

  ivWebAdbRead__deps: ['$ivAdbStreams', '$ivSucceed', '$ivFail'],
  ivWebAdbRead: (number, target, length, timeoutMs, context, value, error) => {
    // As BrowserTransport.cpp has them.
    const END = 0;
    const TIMEOUT = -1;
    const entry = ivAdbStreams[number];
    if (!entry || entry.closed) {
      ivSucceed(context, value, END);
      return;
    }
    const give = (chunk) => {
      const count = Math.min(chunk.length, length);
      // Addresses past 2 GB arrive as negative numbers.
      HEAPU8.set(chunk.subarray(0, count), target >>> 0);
      entry.rest = count < chunk.length ? chunk.subarray(count) : null;
      ivSucceed(context, value, count);
    };
    if (entry.rest) {
      give(entry.rest);
      return;
    }
    const abort = new AbortController();
    entry.abort = abort;
    const timer = setTimeout(() => abort.abort(), timeoutMs);
    Promise.resolve()
        .then(() => entry.stream.read({signal: abort.signal}))
        .then(
            (chunk) => {
              if (chunk === null) ivSucceed(context, value, END);
              else if (chunk.length === 0) ivSucceed(context, value, TIMEOUT);
              else give(chunk);
            },
            (why) => {
              if (entry.closed) ivSucceed(context, value, END);
              else if (abort.signal.aborted) ivSucceed(context, value, TIMEOUT);
              else ivFail(context, value, error, why);
            })
        .finally(() => clearTimeout(timer));
  },

  ivWebAdbWrite__deps: ['$ivAdbStreams', '$ivSucceed', '$ivFail'],
  ivWebAdbWrite: (number, source, length, context, value, error) => {
    const entry = ivAdbStreams[number];
    if (!entry || entry.closed) {
      ivFail(context, value, error, 'the connection is closed');
      return;
    }
    // A copy: WebSockets and data channels refuse shared memory.
    const bytes = HEAPU8.slice(source >>> 0, (source >>> 0) + length);
    Promise.resolve()
        .then(() => entry.stream.write(bytes))
        .then(
            () => ivSucceed(context, value, 0),
            (why) => ivFail(context, value, error, why));
  },

  ivWebAdbCancel__deps: ['$ivAdbClose'],
  ivWebAdbCancel: (number) => ivAdbClose(number),

  ivWebAdbForget__deps: ['$ivAdbStreams', '$ivAdbClose'],
  ivWebAdbForget: (number) => {
    ivAdbClose(number);
    delete ivAdbStreams[number];
  },
});
