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
addToLibrary({
  $ivTestVideo: {log: [], decoder: null, video: null},

  ivTestAddVideo__deps: ['$ivTestVideo'],
  ivTestAddVideo__proxy: 'sync',
  ivTestAddVideo__sig: 'v',
  ivTestAddVideo: () => {
    const state = ivTestVideo;
    state.log = [];
    state.decoder = null;
    state.video = null;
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
      after: (element) => { state.video = element; },
    };
    globalThis.document = {
      getElementById: (id) => id === 'canvas' ? page : null,
      createElement: () => ({
        id: '',
        width: 0,
        height: 0,
        style: {},
        getContext: () => ({
          drawImage: () => {},
        }),
      }),
    };
  },

  ivTestRemoveVideo__proxy: 'sync',
  ivTestRemoveVideo__sig: 'v',
  ivTestRemoveVideo: () => {
    delete globalThis.VideoDecoder;
    delete globalThis.EncodedVideoChunk;
    delete globalThis.document;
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
});
