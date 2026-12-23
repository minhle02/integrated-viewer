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

  // What is left of the rectangles i_rects when i_hole is cut out of them: up to
  // four pieces of each, none of them over another. A rectangle is [x, y, width,
  // height].
  $ivVideoCut: (rects, hole) => {
    const out = [];
    const [hx, hy, hw, hh] = hole;
    for (const rect of rects) {
      const [x, y, w, h] = rect;
      const left = Math.max(x, hx);
      const top = Math.max(y, hy);
      const right = Math.min(x + w, hx + hw);
      const bottom = Math.min(y + h, hy + hh);
      if (left >= right || top >= bottom) {
        out.push(rect);  // the hole does not touch it
        continue;
      }
      if (top > y) out.push([x, y, w, top - y]);
      if (bottom < y + h) out.push([x, bottom, w, y + h - bottom]);
      if (left > x) out.push([x, top, left - x, bottom - top]);
      if (right < x + w) out.push([right, top, x + w - right, bottom - top]);
    }
    return out;
  },

  // Cuts the holes out of the canvas, with a clip-path. i_holes are rectangles
  // in CSS pixels, from the canvas's corner. With no hole that touches the
  // canvas, the clip-path goes.
  $ivVideoClip__deps: ['$ivVideoCut'],
  $ivVideoClip: (canvas, width, height, holes) => {
    let rects = [[0, 0, width, height]];
    for (const hole of holes) rects = ivVideoCut(rects, hole);
    if (rects.length === 1 && rects[0][2] === width && rects[0][3] === height) {
      canvas.style.clipPath = '';
    } else if (rects.length === 0) {
      canvas.style.clipPath = 'inset(100%)';  // all of it is under windows
    } else {
      // The pieces do not overlap, so the fill rule does not matter.
      const parts = rects.map(([x, y, w, h]) => `M${x} ${y}h${w}v${h}h${-w}Z`);
      canvas.style.clipPath = `path('${parts.join('')}')`;
    }
  },

  // Callable from any thread. i_holes points to i_count rectangles of four
  // floats, in Dear ImGui's units: the windows that are over the canvas.
  ivWebVideoPlace__proxy: 'sync',
  ivWebVideoPlace__sig: 'vddddddpi',
  ivWebVideoPlace__deps: ['$ivVideoCanvas', '$ivVideoPage', '$ivVideoClip', '$ivOverlayFollow'],
  ivWebVideoPlace: (x, y, width, height, displayWidth, displayHeight, holes, count) => {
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
    const cut = [];
    const base = holes >>> 2;
    for (let index = 0; index < count; ++index) {
      const at = base + index * 4;
      // Relative to the canvas, in CSS pixels.
      cut.push([(HEAPF32[at] - x) * scaleX, (HEAPF32[at + 1] - y) * scaleY,
                HEAPF32[at + 2] * scaleX, HEAPF32[at + 3] * scaleY]);
    }
    ivVideoClip(canvas, width * scaleX, height * scaleY, cut);
    ivOverlayFollow();  // the plugins' shapes go with the picture
  },

  ivWebVideoHide__proxy: 'sync',
  ivWebVideoHide__sig: 'v',
  ivWebVideoHide__deps: ['$ivVideo', '$ivOverlayFollow'],
  ivWebVideoHide: () => {
    if (ivVideo.canvas) ivVideo.canvas.style.display = 'none';
    ivOverlayFollow();
  },
});
