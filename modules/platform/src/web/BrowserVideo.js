// The browser's side of BrowserVideo: for each BrowserVideo, a VideoDecoder,
// and a canvas over the page that its pictures are drawn on. A shared mirror
// (BrowserSharedMirror.js) can show a media track in a <video> instead, at the
// same place. It all runs on the main thread, where the decoders are. globalThis is that thread's window.
addToLibrary({
  // The videos, by the address of their BrowserVideo. Each has: number, which
  // names its canvas iv-video-<number>; decoder and codec; needKey, which is
  // true when the next packet must be a key packet; canvas and context;
  // element, a <video> for a media track, and live, which is true while it
  // shows in place of the canvas; and overlay, the layer of the plugins'
  // shapes (BrowserOverlay.js). A picture of an old decoder is dropped.
  $ivVideo: {videos: new Map()},

  // The page's canvas of Dear ImGui.
  $ivVideoPage: () => Module['canvas'] ?? globalThis.document.getElementById('canvas'),

  // The video of owner, made when its BrowserVideo is. It takes the lowest
  // number that no other video has.
  $ivVideoOf__deps: ['$ivVideo'],
  $ivVideoOf: (owner) => {
    let video = ivVideo.videos.get(owner);
    if (!video) {
      const used = new Set([...ivVideo.videos.values()].map((other) => other.number));
      let number = 1;
      while (used.has(number)) ++number;
      video = {owner, number, decoder: null, codec: '', needKey: true, canvas: null, context: null,
               element: null, live: false};
      ivVideo.videos.set(owner, video);
    }
    return video;
  },

  // Made at first use, after the page's canvas, so that it is over it. The
  // mouse and keys go through it to Dear ImGui.
  $ivVideoCanvas__deps: ['$ivVideoPage'],
  $ivVideoCanvas: (video) => {
    if (!video.canvas) {
      const canvas = globalThis.document.createElement('canvas');
      canvas.id = `iv-video-${video.number}`;
      canvas.style.position = 'fixed';
      canvas.style.pointerEvents = 'none';
      canvas.style.display = 'none';
      ivVideoPage().after(canvas);
      video.canvas = canvas;
      video.context = canvas.getContext('2d');
    }
    return video.canvas;
  },

  // The <video> of a media track, made at first use. It is under the canvas in
  // the page, so that the overlay, which is after the canvas, is over both.
  // It is muted: a browser starts it with no click of the user then.
  $ivVideoElement__deps: ['$ivVideoCanvas', '$ivVideoPage'],
  $ivVideoElement: (video) => {
    if (!video.element) {
      ivVideoCanvas(video);
      const element = globalThis.document.createElement('video');
      element.id = `iv-video-live-${video.number}`;
      element.muted = true;
      element.autoplay = true;
      element.playsInline = true;
      element.disablePictureInPicture = true;
      element.style.position = 'fixed';
      element.style.pointerEvents = 'none';
      element.style.display = 'none';
      // The rectangle has the shape of the video already.
      element.style.objectFit = 'fill';
      ivVideoPage().after(element);
      video.element = element;
    }
    return video.element;
  },

  // What shows the pictures now: the <video> or the canvas. Null before the
  // first use.
  $ivVideoStage: (video) => video.live ? video.element : video.canvas,

  // Shows the <video> in place of the canvas, or the canvas again. The one
  // that comes takes the place of the other.
  $ivVideoSetLive__deps: ['$ivVideoCanvas', '$ivVideoElement'],
  $ivVideoSetLive: (video, live) => {
    if (video.live === live) return;
    const canvas = ivVideoCanvas(video);
    const element = ivVideoElement(video);
    const [from, to] = live ? [canvas, element] : [element, canvas];
    for (const key of ['left', 'top', 'width', 'height', 'clipPath', 'display']) {
      to.style[key] = from.style[key] ?? '';
    }
    from.style.display = 'none';
    video.live = live;
  },

  // Gives the <video> a media track to show, or takes it away with null. The
  // track belongs to who gave it: it is not stopped.
  $ivVideoSetTrack__deps: ['$ivVideoElement'],
  $ivVideoSetTrack: (video, track) => {
    if (!track && !video.element) return;
    const element = ivVideoElement(video);
    element.srcObject = track ? new globalThis.MediaStream([track]) : null;
    // autoplay is enough, but for a browser that paused the element.
    if (track) element.play?.()?.catch?.((why) => console.warn('iv: the video waits:', why));
  },

  // Lets the decoder go. The next key packet makes a new one.
  $ivVideoClose: (video) => {
    const decoder = video.decoder;
    video.decoder = null;
    video.codec = '';
    video.needKey = true;
    try {
      decoder?.close();
    } catch (why) {
      // It had closed itself, after an error.
    }
  },

  // The video cannot go on: BrowserVideo keeps why, for the next push.
  $ivVideoFail__deps: ['$ivVideoClose', '$stringToNewUTF8', 'malloc', 'free',
                       'ivBrowserVideoFailed'],
  $ivVideoFail: (video, why) => {
    ivVideoClose(video);
    const text = stringToNewUTF8(String(why?.message || why || 'the decoder failed'));
    try {
      _ivBrowserVideoFailed(video.owner, text);
    } finally {
      _free(text);
    }
  },

  $ivVideoOpen__deps: ['$ivVideoCanvas', '$ivVideoClose', '$ivVideoFail'],
  $ivVideoOpen: (video, codec) => {
    ivVideoClose(video);
    const canvas = ivVideoCanvas(video);
    const decoder = new globalThis.VideoDecoder({
      output: (picture) => {
        try {
          if (decoder === video.decoder) {
            if (canvas.width !== picture.displayWidth || canvas.height !== picture.displayHeight) {
              canvas.width = picture.displayWidth;
              canvas.height = picture.displayHeight;
            }
            video.context.drawImage(picture, 0, 0);
          }
        } finally {
          picture.close();
        }
      },
      error: (why) => {
        if (decoder === video.decoder) ivVideoFail(video, why);
      },
    });
    video.decoder = decoder;
    video.codec = codec;
    // No description: the decoder reads Annex B, with SPS and PPS in the packet.
    decoder.configure({codec, optimizeForLatency: true});
  },

  // Callable from any thread. Gives owner its number now, so that the videos
  // are numbered in the order that they are made.
  ivWebVideoAdd__proxy: 'sync',
  ivWebVideoAdd__sig: 'vp',
  ivWebVideoAdd__deps: ['$ivVideoOf'],
  ivWebVideoAdd: (owner) => {
    ivVideoOf(owner);
  },

  // Callable from any thread.
  ivWebVideoOffered__proxy: 'sync',
  ivWebVideoOffered__sig: 'i',
  ivWebVideoOffered: () => typeof globalThis.VideoDecoder === 'function' &&
      typeof globalThis.EncodedVideoChunk === 'function' ? 1 : 0,

  // The three that follow are called on the main thread.
  ivWebVideoPush__deps: ['$ivVideoOf', '$ivVideoOpen', '$ivVideoFail', '$UTF8ToString'],
  ivWebVideoPush: (owner, bytes, length, pts, isKey, codecText) => {
    const video = ivVideoOf(owner);
    if (!isKey && video.needKey) return;
    try {
      if (isKey) {
        const codec = UTF8ToString(codecText);
        if (!video.decoder || video.codec !== codec) ivVideoOpen(video, codec);
        video.needKey = false;
      }
      // A copy: the bytes are WebAssembly's, which the sink frees at once.
      // Addresses past 2 GB arrive as negative numbers.
      const data = HEAPU8.slice(bytes >>> 0, (bytes >>> 0) + length);
      video.decoder.decode(new globalThis.EncodedVideoChunk({
        type: isKey ? 'key' : 'delta',
        timestamp: pts,
        data,
      }));
    } catch (why) {
      ivVideoFail(video, why);
    }
  },

  ivWebVideoReset__deps: ['$ivVideo', '$ivVideoClose'],
  ivWebVideoReset: (owner) => {
    const video = ivVideo.videos.get(owner);
    if (video) ivVideoClose(video);
  },

  // The BrowserVideo goes: so do its decoder, its canvas and its overlay.
  ivWebVideoForget__deps: ['$ivVideo', '$ivVideoClose'],
  ivWebVideoForget: (owner) => {
    const video = ivVideo.videos.get(owner);
    if (!video) return;
    ivVideoClose(video);
    video.overlay?.canvas?.remove?.();
    video.canvas?.remove?.();
    if (video.element) {
      video.element.srcObject = null;
      video.element.remove?.();
    }
    ivVideo.videos.delete(owner);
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
  ivWebVideoPlace__sig: 'vpddddddpi',
  ivWebVideoPlace__deps: ['$ivVideoOf', '$ivVideoCanvas', '$ivVideoElement', '$ivVideoPage', '$ivVideoClip',
                          '$ivOverlayFollow'],
  ivWebVideoPlace: (owner, x, y, width, height, displayWidth, displayHeight, holes, count) => {
    const video = ivVideoOf(owner);
    const canvas = video.live ? ivVideoElement(video) : ivVideoCanvas(video);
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
    ivOverlayFollow(video);  // the plugins' shapes go with the picture
  },

  ivWebVideoHide__proxy: 'sync',
  ivWebVideoHide__sig: 'vp',
  ivWebVideoHide__deps: ['$ivVideo', '$ivVideoStage', '$ivOverlayFollow'],
  ivWebVideoHide: (owner) => {
    const video = ivVideo.videos.get(owner);
    const stage = video ? ivVideoStage(video) : null;
    if (!stage) return;
    stage.style.display = 'none';
    ivOverlayFollow(video);
  },
});
