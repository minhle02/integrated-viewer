// The helper of remote-logs on the web: a Worker of the page. main.lua tells
// its commands and its lines. It speaks to sdk/python/examples/host.py, over
// a WebSocket and with fetch.
//
// The Worker starts from a blob, so each URL must be a full one. With no
// server, it is the site of the page.
'use strict';

const LENGTH_BYTES = 4;
// The pause between two "share" lines.
const SHARE_MS = 100;

const say = (line) => postMessage(line + '\n');

/** The address of a path of the server. */
function addressOf(server, path) {
  return new URL(path, server || self.location.origin);
}

/** A WebSocket to the server. Resolves when it is open. */
function connect(server) {
  const url = addressOf(server, '/remote');
  url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:';
  const socket = new WebSocket(url.href);
  socket.binaryType = 'arraybuffer';
  return new Promise((resolve, reject) => {
    socket.onopen = () => resolve(socket);
    socket.onerror = () => reject(new Error('the server cannot be reached'));
  });
}

/** Asks each question in turn, over one connection, and gives the answers. */
async function ask(server, questions) {
  const socket = await connect(server);
  try {
    const answers = [];
    for (const question of questions) {
      const text = await new Promise((resolve, reject) => {
        socket.onmessage = ({data}) => {
          if (typeof data === 'string') resolve(data);
        };
        socket.onclose = () => reject(new Error('the server closed the connection'));
        socket.send(JSON.stringify(
            typeof question === 'function' ? question(answers) : question));
      });
      const answer = JSON.parse(text);
      if (answer.error) throw new Error(answer.error);
      answers.push(answer);
    }
    return answers;
  } finally {
    socket.onclose = null;
    socket.close();
  }
}

async function namesOf(server, ticket) {
  const [{names}] = await ask(server, [{ticket}]);
  return names;
}

/**
 * The URL of these logs of the ticket, one after another. With no names, of
 * all. It works once.
 */
async function linkOf(server, ticket, wanted) {
  const [, {url}] = await ask(
      server,
      [{ticket}, ([{names}]) => ({save: wanted.length > 0 ? wanted : names})]);
  return addressOf(server, url).href;
}

/** Writes the logs to a file of OPFS, part by part. */
async function download(server, ticket, path, wanted) {
  const response = await fetch(await linkOf(server, ticket, wanted));
  if (!response.ok) throw new Error(`the server answered ${response.status}`);
  const total = Number(response.headers.get('Content-Length'));

  const folders = path.split('/').filter((part) => part !== '');
  const name = folders.pop();
  let folder = await navigator.storage.getDirectory();
  for (const part of folders) folder = await folder.getDirectoryHandle(part);
  const handle = await folder.getFileHandle(name, {create: true});
  const file = await handle.createSyncAccessHandle();
  try {
    file.truncate(0);
    let done = 0;
    let said = 0;
    const reader = response.body.getReader();
    for (;;) {
      const part = await reader.read();
      if (part.done) break;
      for (let at = 0; at < part.value.length;) {
        const wrote = file.write(part.value.subarray(at), {at: done});
        if (wrote === 0) throw new Error('no space for the log');
        at += wrote;
        done += wrote;
      }
      if (total > 0 && Date.now() - said >= SHARE_MS) {
        said = Date.now();
        say(`share ${Math.min(done / total, 1).toFixed(3)}`);
      }
    }
    file.flush();
  } finally {
    file.close();  // the log cannot be read before
  }
}

/** Takes bytes in any parts, and gives each message with no length. */
class Messages {
  #parts = new Uint8Array(0);

  add(bytes) {
    const joined = new Uint8Array(this.#parts.length + bytes.length);
    joined.set(this.#parts);
    joined.set(bytes, this.#parts.length);
    const view = new DataView(joined.buffer);
    const messages = [];
    let at = 0;
    while (joined.length - at >= LENGTH_BYTES) {
      const end = at + LENGTH_BYTES + view.getUint32(at, true);
      if (end > joined.length) break;
      messages.push(joined.slice(at + LENGTH_BYTES, end));
      at = end;
    }
    this.#parts = joined.slice(at);
    return messages;
  }
}

/**
 * Carries the messages of the engine until the input ends or the connection is
 * lost. One message of the WebSocket is one message of the engine. The app has
 * a length in front of each.
 */
async function carry(server, input) {
  const socket = await connect(server);
  const lost = new Promise((_, reject) => {
    socket.onclose = ({reason}) =>
        reject(new Error(reason || 'the server closed the connection'));
  });
  socket.onmessage = ({data}) => {
    if (typeof data === 'string') return;
    const framed = new Uint8Array(LENGTH_BYTES + data.byteLength);
    new DataView(framed.buffer).setUint32(0, data.byteLength, true);
    framed.set(new Uint8Array(data), LENGTH_BYTES);
    postMessage(framed.buffer, [framed.buffer]);
  };
  const messages = new Messages();
  const ended = input((bytes) => {
    for (const message of messages.add(bytes)) socket.send(message);
  });
  await Promise.race([lost, ended]);
  socket.onclose = null;
  socket.close();
}

// What the app posts after the first message: bytes, then null at the end.
// What comes before the connection is open waits.
const waiting = [];
let take = (data) => waiting.push(data);
const input = (onBytes) => new Promise((resolve) => {
  take = (data) => data === null ? resolve() : onBytes(new Uint8Array(data));
  waiting.splice(0).forEach((data) => take(data));
});

async function run([command, server, ticket, ...rest]) {
  if (command === 'engine') {
    try {
      await carry(server, input);
    } catch (why) {
      console.error(why.message);  // the output is for the engine only
    }
    return;
  }
  try {
    if (command === 'names') {
      for (const name of await namesOf(server, ticket)) say(`name ${name}`);
    } else if (command === 'link') {
      say(`link ${await linkOf(server, ticket, rest)}`);
    } else if (command === 'download') {
      const [path, ...wanted] = rest;
      await download(server, ticket, path, wanted);
      say('saved');
    } else {
      say(`error no command ${command}`);
    }
  } catch (why) {
    say(`error ${why.message}`);
  }
}

self.onmessage = ({data}) => {
  self.onmessage = (event) => take(event.data);
  run(data.args).then(() => self.close());
};
