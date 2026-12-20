// The browser's side of BrowserVideo: a VideoDecoder, and a canvas over the
// page that its pictures are drawn on. It all runs on the main thread, where
// the decoder is. globalThis is that thread's window.
addToLibrary({
  // One video at a time. owner is the BrowserVideo that pushes. needKey: the
  // next packet must be a key packet. A picture of an old decoder is dropped.
  $ivVideo: {owner: 0, decoder: null, codec: '', needKey: true, canvas: null, context: null},

  // The page's canvas of Dear ImGui.
  $ivVideoPage: () => Module['canvas'] ?? globalThis.document.getElementById('canvas'),

  // Made at first use, after the page's canvas, so that it is over it. The
  // mouse and keys go through it to Dear ImGui.
  $ivVideoCanvas__deps: ['$ivVideo', '$ivVideoPage'],
  $ivVideoCanvas: () => {
    if (!ivVideo.canvas) {
      const canvas = globalThis.document.createElement('canvas');
      canvas.id = 'iv-video';
      canvas.style.position = 'fixed';
      canvas.style.pointerEvents = 'none';
      canvas.style.display = 'none';
      ivVideoPage().after(canvas);
      ivVideo.canvas = canvas;
      ivVideo.context = canvas.getContext('2d');
    }
    return ivVideo.canvas;
  },

  // Lets the decoder go. The next key packet makes a new one.
  $ivVideoClose__deps: ['$ivVideo'],
  $ivVideoClose: () => {
    const decoder = ivVideo.decoder;
    ivVideo.decoder = null;
    ivVideo.codec = '';
    ivVideo.needKey = true;
    try {
      decoder?.close();
    } catch (why) {
      // It had closed itself, after an error.
    }
  },

  // The video cannot go on: BrowserVideo keeps why, for the next push.
  $ivVideoFail__deps: ['$ivVideo', '$ivVideoClose', '$stringToNewUTF8', 'malloc', 'free',
                       'ivBrowserVideoFailed'],
  $ivVideoFail: (why) => {
    ivVideoClose();
    if (!ivVideo.owner) return;
    const text = stringToNewUTF8(String(why?.message || why || 'the decoder failed'));
    try {
      _ivBrowserVideoFailed(ivVideo.owner, text);
    } finally {
      _free(text);
    }
  },

  $ivVideoOpen__deps: ['$ivVideo', '$ivVideoCanvas', '$ivVideoClose', '$ivVideoFail'],
  $ivVideoOpen: (codec) => {
    ivVideoClose();
    const canvas = ivVideoCanvas();
    const decoder = new globalThis.VideoDecoder({
      output: (picture) => {
        try {
          if (decoder === ivVideo.decoder) {
            if (canvas.width !== picture.displayWidth || canvas.height !== picture.displayHeight) {
              canvas.width = picture.displayWidth;
              canvas.height = picture.displayHeight;
            }
            ivVideo.context.drawImage(picture, 0, 0);
          }
        } finally {
          picture.close();
        }
      },
      error: (why) => {
        if (decoder === ivVideo.decoder) ivVideoFail(why);
      },
    });
    ivVideo.decoder = decoder;
    ivVideo.codec = codec;
    // No description: the decoder reads Annex B, with SPS and PPS in the packet.
    decoder.configure({codec, optimizeForLatency: true});
  },

  // Callable from any thread.
  ivWebVideoOffered__proxy: 'sync',
  ivWebVideoOffered__sig: 'i',
  ivWebVideoOffered: () => typeof globalThis.VideoDecoder === 'function' &&
      typeof globalThis.EncodedVideoChunk === 'function' ? 1 : 0,

  // The three that follow are called on the main thread.
  ivWebVideoPush__deps: ['$ivVideo', '$ivVideoOpen', '$ivVideoFail', '$UTF8ToString'],
  ivWebVideoPush: (owner, bytes, length, pts, isKey, codecText) => {
    ivVideo.owner = owner;
    if (!isKey && ivVideo.needKey) return;
    try {
      if (isKey) {
        const codec = UTF8ToString(codecText);
        if (!ivVideo.decoder || ivVideo.codec !== codec) ivVideoOpen(codec);
        ivVideo.needKey = false;
      }
      // A copy: the bytes are WebAssembly's, which the sink frees at once.
      // Addresses past 2 GB arrive as negative numbers.
      const data = HEAPU8.slice(bytes >>> 0, (bytes >>> 0) + length);
      ivVideo.decoder.decode(new globalThis.EncodedVideoChunk({
        type: isKey ? 'key' : 'delta',
        timestamp: pts,
        data,
      }));
    } catch (why) {
      ivVideoFail(why);
    }
  },

  ivWebVideoReset__deps: ['$ivVideo', '$ivVideoClose'],
  ivWebVideoReset: (owner) => {
    if (ivVideo.owner === owner) ivVideoClose();
  },

  ivWebVideoForget__deps: ['$ivVideo', '$ivVideoClose'],
  ivWebVideoForget: (owner) => {
    if (ivVideo.owner !== owner) return;
    ivVideoClose();
    ivVideo.owner = 0;
  },

  // Callable from any thread.
  ivWebVideoPlace__proxy: 'sync',
  ivWebVideoPlace__sig: 'vdddddd',
  ivWebVideoPlace__deps: ['$ivVideoCanvas', '$ivVideoPage'],
  ivWebVideoPlace: (x, y, width, height, displayWidth, displayHeight) => {
    const canvas = ivVideoCanvas();
    const page = ivVideoPage().getBoundingClientRect();
    // From Dear ImGui's units to CSS pixels.
    const scaleX = displayWidth > 0 ? page.width / displayWidth : 1;
    const scaleY = displayHeight > 0 ? page.height / displayHeight : 1;
    canvas.style.left = `${page.left + x * scaleX}px`;
    canvas.style.top = `${page.top + y * scaleY}px`;
    canvas.style.width = `${width * scaleX}px`;
    canvas.style.height = `${height * scaleY}px`;
    canvas.style.display = 'block';
  },

  ivWebVideoHide__proxy: 'sync',
  ivWebVideoHide__sig: 'v',
  ivWebVideoHide__deps: ['$ivVideo'],
  ivWebVideoHide: () => {
    if (ivVideo.canvas) ivVideo.canvas.style.display = 'none';
  },
});
