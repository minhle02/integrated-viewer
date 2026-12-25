// Stands in for the browser's VideoDecoder, EncodedVideoChunk and document, on
// the main thread, where the page's would be. What the fake sees goes into a
// log of lines, which a test reads whole:
//   new               a decoder was made
//   configure CODEC   it was configured
//   decode KIND PTS N a chunk, of N bytes
//   close             a decoder was closed
// A chunk whose first byte is 255 makes the decoder fail, a little later. A
// codec "bad" makes configure throw. Any other chunk gives a picture of 64x48
// a little later.
// The canvases of the overlays, made after the videos', are kept too: the last
// one made, and all of them. Their 2D contexts write what they draw into a
// second log.
addToLibrary({
  $ivTestVideo: {log: [], decoder: null, video: null, videos: [], overlay: null, overlays: [],
                 drawLog: []},

  // A 2D context that writes each drawing call into drawLog.
  $ivTestContext__deps: ['$ivTestVideo'],
  $ivTestContext: () => {
    const log = (text) => ivTestVideo.drawLog.push(text);
    return {
      fillStyle: '',
      strokeStyle: '',
      lineWidth: 1,
      font: '',
      textBaseline: '',
      drawImage: () => {},
      setTransform(a, b, c, d, e, f) { log(`transform ${a} ${b} ${c} ${d} ${e} ${f}`); },
      clearRect(x, y, w, h) { log(`clear ${x} ${y} ${w} ${h}`); },
      beginPath() {},
      moveTo(x, y) { log(`move ${x} ${y}`); },
      lineTo(x, y) { log(`line ${x} ${y}`); },
      rect(x, y, w, h) { log(`rect ${x} ${y} ${w} ${h}`); },
      roundRect(x, y, w, h, r) { log(`round ${x} ${y} ${w} ${h} ${r}`); },
      arc(x, y, r) { log(`arc ${x} ${y} ${r}`); },
      fill() { log(`fill ${this.fillStyle}`); },
      stroke() { log(`stroke ${this.strokeStyle} ${this.lineWidth}`); },
      fillText(text, x, y) { log(`text ${text} ${x} ${y} ${this.font} ${this.textBaseline}`); },
      measureText: (text) => ({width: text.length * 5}),
    };
  },

  ivTestAddVideo__deps: ['$ivTestVideo', '$ivTestContext'],
  ivTestAddVideo__proxy: 'sync',
  ivTestAddVideo__sig: 'v',
  ivTestAddVideo: () => {
    const state = ivTestVideo;
    state.log = [];
    state.decoder = null;
    state.video = null;
    state.videos = [];
    state.overlay = null;
    state.overlays = [];
    state.drawLog = [];
    globalThis.devicePixelRatio = 1;
    globalThis.EncodedVideoChunk = class {
      constructor(init) {
        this.type = init.type;
        this.timestamp = init.timestamp;
        this.data = init.data;
      }
    };
    globalThis.VideoDecoder = class {
      constructor(init) {
        this.output = init.output;
        this.error = init.error;
        this.state = 'unconfigured';
        state.decoder = this;
        state.log.push('new');
      }
      configure(config) {
        state.log.push(`configure ${config.codec}`);
        if (config.codec === 'bad') throw new Error('this codec is not supported');
        this.state = 'configured';
      }
      decode(chunk) {
        if (this.state !== 'configured') throw new Error('the decoder is not configured');
        state.log.push(`decode ${chunk.type} ${chunk.timestamp} ${chunk.data.length}`);
        setTimeout(() => {
          if (this.state !== 'configured') return;
          if (chunk.data[0] === 255) {
            this.error(new Error('could not decode'));
          } else {
            this.output({displayWidth: 64, displayHeight: 48, close() {}});
          }
        }, 0);
      }
      close() {
        if (this.state === 'closed') throw new Error('already closed');
        this.state = 'closed';
        state.log.push('close');
      }
    };
    const page = {
      getBoundingClientRect: () => ({left: 10, top: 20, width: 800, height: 400}),
      // The video canvases: the last one made, and all of them.
      after: (element) => {
        state.video = element;
        state.videos.push(element);
      },
    };
    globalThis.document = {
      getElementById: (id) => id === 'canvas' ? page : null,
      createElement: () => ({
        id: '',
        width: 0,
        height: 0,
        style: {},
        removed: false,
        after: (element) => {
          state.overlay = element;
          state.overlays.push(element);
        },
        remove() { this.removed = true; },
        getContext: () => ivTestContext(),
      }),
    };
  },

  ivTestRemoveVideo__proxy: 'sync',
  ivTestRemoveVideo__sig: 'v',
  ivTestRemoveVideo: () => {
    delete globalThis.VideoDecoder;
    delete globalThis.EncodedVideoChunk;
    delete globalThis.document;
    delete globalThis.devicePixelRatio;
  },

  ivTestSetPixelRatio__proxy: 'sync',
  ivTestSetPixelRatio__sig: 'vd',
  ivTestSetPixelRatio: (ratio) => { globalThis.devicePixelRatio = ratio; },

  // The drawing calls of the overlay, joined with "|", and then none.
  ivTestOverlayLog__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestOverlayLog__proxy: 'sync',
  ivTestOverlayLog__sig: 'ipi',
  ivTestOverlayLog: (target, size) => {
    const text = ivTestVideo.drawLog.join('|');
    ivTestVideo.drawLog = [];
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // The style of the overlay's canvas, as "id display position events left top
  // width height size clip", or "none" before it exists.
  ivTestOverlayStyle__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestOverlayStyle__proxy: 'sync',
  ivTestOverlayStyle__sig: 'ipi',
  ivTestOverlayStyle: (target, size) => {
    const overlay = ivTestVideo.overlay;
    const text = overlay ?
        [overlay.id, overlay.style.display, overlay.style.position, overlay.style.pointerEvents,
         overlay.style.left, overlay.style.top, overlay.style.width, overlay.style.height,
         `${overlay.width}x${overlay.height}`, overlay.style.clipPath || '-'].join(' ') :
        'none';
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // Each overlay canvas that was made, as "id display left removed", joined
  // by "|".
  ivTestOverlayCanvases__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestOverlayCanvases__proxy: 'sync',
  ivTestOverlayCanvases__sig: 'ipi',
  ivTestOverlayCanvases: (target, size) => {
    const text = ivTestVideo.overlays.map((overlay) =>
        [overlay.id, overlay.style.display, overlay.style.left,
         overlay.removed ? 'removed' : 'kept'].join(' ')).join('|');
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // The log, joined with "|". Returns the length it needs.
  ivTestVideoLog__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestVideoLog__proxy: 'sync',
  ivTestVideoLog__sig: 'ipi',
  ivTestVideoLog: (target, size) => {
    const text = ivTestVideo.log.join('|');
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // The clip-path of the video canvas, "" if it has none.
  ivTestVideoClip__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestVideoClip__proxy: 'sync',
  ivTestVideoClip__sig: 'ipi',
  ivTestVideoClip: (target, size) => {
    const text = ivTestVideo.video?.style.clipPath ?? '';
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // The style of the video canvas, as "display left top width height size",
  // or "none" before it exists.
  ivTestVideoStyle__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestVideoStyle__proxy: 'sync',
  ivTestVideoStyle__sig: 'ipi',
  ivTestVideoStyle: (target, size) => {
    const video = ivTestVideo.video;
    const text = video ?
        [video.id, video.style.display, video.style.position, video.style.pointerEvents,
         video.style.left, video.style.top, video.style.width, video.style.height,
         `${video.width}x${video.height}`].join(' ') :
        'none';
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },

  // Each video canvas that was made, as "id display left removed", joined by
  // "|".
  ivTestVideoCanvases__deps: ['$ivTestVideo', '$stringToUTF8', '$lengthBytesUTF8'],
  ivTestVideoCanvases__proxy: 'sync',
  ivTestVideoCanvases__sig: 'ipi',
  ivTestVideoCanvases: (target, size) => {
    const text = ivTestVideo.videos.map((video) =>
        [video.id, video.style.display, video.style.left, video.removed ? 'removed' : 'kept']
            .join(' ')).join('|');
    stringToUTF8(text, target, size);
    return lengthBytesUTF8(text);
  },
});
