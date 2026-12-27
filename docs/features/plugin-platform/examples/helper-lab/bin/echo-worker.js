// The Worker of helper-lab on the web: it gives back each frame of its input,
// as bin/echo.py does on desktop. A frame is [u32 length, little-endian]
// [u8 kind] [payload]. The answer has the kind + 1, and the payload in
// capitals. The message null (the end of the input) ends it.

let waiting = new Uint8Array(0);
let frames = 0;
let started = false;

function join(a, b) {
  const out = new Uint8Array(a.length + b.length);
  out.set(a, 0);
  out.set(b, a.length);
  return out;
}

function answer(kind, payload) {
  const text = new TextDecoder().decode(payload).toUpperCase();
  const bytes = new TextEncoder().encode(text);
  const frame = new Uint8Array(5 + bytes.length);
  new DataView(frame.buffer).setUint32(0, bytes.length, true);
  frame[4] = (kind + 1) % 256;
  frame.set(bytes, 5);
  postMessage(frame.buffer, [frame.buffer]);
}

onmessage = (event) => {
  if (!started) {  // the first message: { args, assets }
    started = true;
    console.error('echo-worker.js: ready, args ' + event.data.args.join(' '));
    return;
  }
  if (event.data === null) {
    console.error('echo-worker.js: ' + frames + ' frames');
    close();
    return;
  }
  waiting = join(waiting, new Uint8Array(event.data));
  while (waiting.length >= 5) {
    const view = new DataView(waiting.buffer, waiting.byteOffset);
    const length = view.getUint32(0, true);
    if (waiting.length < 5 + length) break;
    answer(waiting[4], waiting.subarray(5, 5 + length));
    waiting = waiting.slice(5 + length);
    frames += 1;
  }
};
