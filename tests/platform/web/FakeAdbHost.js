// Stands in for a page's window.ivAdbHost, on the main thread, where the page's
// would be. Behind it is an adb server of two devices: "good", whose log is
// `lines` lines in pieces of many sizes and then silence, and "gone", whose log
// ends at once.
//
// For the transport's own tests it also takes: "echo:TEXT" gives TEXT back,
// "big:N" gives N bytes in one piece, "slow" is a write taken only after half a
// second, closed or not, "end" ends the connection and "break" loses it.
addToLibrary({
  $ivTestAdb: {open: 0, refusal: ''},

  ivTestAddAdbHost__deps: ['$ivTestAdb'],
  ivTestAddAdbHost__proxy: 'sync',
  ivTestAddAdbHost__sig: 'vi',
  ivTestAddAdbHost: (lines) => {
    const encoder = new TextEncoder();
    const decoder = new TextDecoder();
    const counted = (text) => text.length.toString(16).padStart(4, '0') + text;
    const log = () => {
      let text = '';
      for (let line = 0; line < lines; ++line) {
        text += `11-29 09:21:04.103  1  2 D Tag: line ${line}\n`;
      }
      return encoder.encode(text);
    };
    const connect = () => {
      const queue = [];
      let wake = null;
      let closed = false;
      let ended = false;
      let broken = false;
      const push = (chunk) => {
        queue.push(typeof chunk === 'string' ? encoder.encode(chunk) : chunk);
        wake?.();
      };
      const finish = (how) => {
        if (how === 'broken') broken = true;
        else ended = true;
        wake?.();
      };
      const answer = (request) => {
        if (request === 'host:track-devices') {
          push('OKAY' + counted('good\tdevice\ngone\tdevice\n'));
        } else if (request.startsWith('host:transport:')) {
          const serial = request.slice('host:transport:'.length);
          connection.serial = serial;
          if (serial === 'good' || serial === 'gone') push('OKAY');
          else push('FAIL' + counted('device not found'));
        } else if (request.startsWith('exec:logcat')) {
          push('OKAY');
          if (connection.serial === 'gone') {
            finish('ended');
            return;
          }
          const bytes = log();
          // Pieces of many sizes, which cut lines anywhere.
          for (let at = 0; at < bytes.length;) {
            const size = 1 + (at * 7919) % 8000;
            push(bytes.slice(at, at + size));
            at += size;
          }
        } else if (request.startsWith('echo:')) {
          push(request.slice('echo:'.length));
        } else if (request.startsWith('big:')) {
          const bytes = new Uint8Array(Number(request.slice('big:'.length)));
          for (let at = 0; at < bytes.length; ++at) bytes[at] = at % 251;
          push(bytes);
        } else {
          finish(request === 'break' ? 'broken' : 'ended');
        }
      };
      const connection = {
        serial: '',
        read: ({signal}) => new Promise((resolve, reject) => {
          const done = (how, what) => {
            wake = null;
            signal.removeEventListener('abort', abort);
            how(what);
          };
          const abort = () => done(reject, signal.reason);
          const look = () => {
            if (closed) done(resolve, null);
            else if (queue.length) done(resolve, queue.shift());
            else if (broken) done(reject, new Error('the connection to the host was lost'));
            else if (ended) done(resolve, null);
          };
          signal.addEventListener('abort', abort, {once: true});
          wake = look;
          look();
        }),
        write: async (bytes) => {
          if (bytes.buffer instanceof SharedArrayBuffer) {
            throw new Error('a host must not be given shared memory');
          }
          // Requests come with their length, 4 hex digits, one per write.
          const text = decoder.decode(bytes);
          if (text === 'slow') {
            await new Promise((resolve) => setTimeout(resolve, 500));
            return;
          }
          answer(/^[0-9a-f]{4}/.test(text) ? text.slice(4) : text);
        },
        close: () => {
          if (closed) return;
          closed = true;
          --ivTestAdb.open;
          wake?.();
        },
      };
      ++ivTestAdb.open;
      return connection;
    };
    globalThis.ivAdbHost = {
      open: async () => {
        if (ivTestAdb.refusal) throw new Error(ivTestAdb.refusal);
        return connect();
      },
    };
  },

  // From now on every connection is refused, with this reason.
  ivTestRefuseAdb__deps: ['$ivTestAdb', '$UTF8ToString'],
  ivTestRefuseAdb__proxy: 'sync',
  ivTestRefuseAdb__sig: 'vp',
  ivTestRefuseAdb: (reason) => {
    ivTestAdb.refusal = UTF8ToString(reason);
  },

  // How many connections are open.
  ivTestOpenAdbCount__deps: ['$ivTestAdb'],
  ivTestOpenAdbCount__proxy: 'sync',
  ivTestOpenAdbCount__sig: 'i',
  ivTestOpenAdbCount: () => ivTestAdb.open,
});
