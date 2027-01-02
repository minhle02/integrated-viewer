// The browser's side of BrowserOverlay: for each video, a canvas over the
// video's canvas, where the plugins of its mirror draw their shapes. Dear ImGui
// draws under the videos, so the shapes need their own canvases. Each has the
// place, the size and the holes of its video's canvas: BrowserVideo.js calls
// ivOverlayFollow each time it moves or hides a video, and removes the canvas
// when the video goes.
// It all runs on the main thread. globalThis is that thread's window.
addToLibrary({
  // The layer of a video, kept in the video's entry: the canvas, named
  // iv-overlay-<number of the video>, and its context; numbers and texts, the
  // last commands, to draw again after a resize.
  $ivOverlayOf: (video) => {
    video.overlay ??= {canvas: null, context: null, numbers: [], texts: []};
    return video.overlay;
  },

  // Made at the first draw, after the video's canvas, so that it is over it.
  // The mouse and keys go through it to Dear ImGui.
  $ivOverlayCanvas__deps: ['$ivOverlayOf', '$ivVideoCanvas'],
  $ivOverlayCanvas: (video) => {
    const layer = ivOverlayOf(video);
    if (!layer.canvas) {
      const canvas = globalThis.document.createElement('canvas');
      canvas.id = `iv-overlay-${video.number}`;
      canvas.style.position = 'fixed';
      canvas.style.pointerEvents = 'none';
      canvas.style.display = 'none';
      ivVideoCanvas(video).after(canvas);
      layer.canvas = canvas;
      layer.context = canvas.getContext('2d');
    }
    return layer.canvas;
  },

  // Takes the place, the holes and the display of what shows the video. Its
  // pixels are its CSS size times devicePixelRatio. A new size clears the
  // canvas, so the last commands are drawn again; repaint draws them anyway.
  $ivOverlayFollow__deps: ['$ivOverlayPaint', '$ivVideoStage'],
  $ivOverlayFollow: (video, repaint = false) => {
    const canvas = video.overlay?.canvas;
    if (!canvas) return;
    const source = ivVideoStage(video);
    if (!source) {
      canvas.style.display = 'none';
      return;
    }
    for (const key of ['left', 'top', 'width', 'height', 'clipPath', 'display']) {
      canvas.style[key] = source.style[key];
    }
    const ratio = globalThis.devicePixelRatio || 1;
    const width = Math.max(1, Math.round((parseFloat(source.style.width) || 0) * ratio));
    const height = Math.max(1, Math.round((parseFloat(source.style.height) || 0) * ratio));
    if (canvas.width !== width || canvas.height !== height) {
      canvas.width = width;
      canvas.height = height;
      repaint = true;
    }
    if (repaint) ivOverlayPaint(video.overlay);
  },

  // A color of Dear ImGui (red in the low byte) as CSS.
  $ivOverlayColor: (packed) => {
    const red = packed & 0xff;
    const green = (packed >>> 8) & 0xff;
    const blue = (packed >>> 16) & 0xff;
    const alpha = ((packed >>> 24) & 0xff) / 255;
    return `rgba(${red}, ${green}, ${blue}, ${alpha})`;
  },

  $ivOverlayFont: (size, strong) => `${strong ? 600 : 400} ${size}px sans-serif`,

  // Draws the last commands. See OverlayCommand in OverlayPainter.h: the width
  // and height of the picture in UI units, then each command with its numbers.
  // Points are in UI units, from the picture's corner. A color of -1 is none.
  $ivOverlayPaint__deps: ['$ivOverlayColor', '$ivOverlayFont'],
  $ivOverlayPaint: (layer) => {
    const {canvas, context, numbers, texts} = layer;
    if (!canvas || !context) return;
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.clearRect(0, 0, canvas.width, canvas.height);
    if (numbers.length < 2 || !(numbers[0] > 0) || !(numbers[1] > 0)) return;
    // From UI units to the canvas's pixels.
    context.setTransform(canvas.width / numbers[0], 0, 0, canvas.height / numbers[1], 0, 0);
    const fill = (color) => {
      if (color < 0) return false;
      context.fillStyle = ivOverlayColor(color);
      return true;
    };
    const stroke = (color, width) => {
      if (color < 0) return false;
      context.strokeStyle = ivOverlayColor(color);
      context.lineWidth = width;
      return true;
    };
    const box = (x, y, w, h, radius) => {
      context.beginPath();
      if (radius > 0 && typeof context.roundRect === 'function') {
        context.roundRect(x, y, w, h, radius);
      } else {
        context.rect(x, y, w, h);
      }
    };
    // Each line of the text under the one before. The top left corner is at x, y.
    const write = (x, y, size, text) => {
      context.textBaseline = 'top';
      text.split('\n').forEach((line, index) => context.fillText(line, x, y + index * size));
    };
    let at = 2;
    while (at < numbers.length) {
      const code = numbers[at];
      const n = numbers.subarray(at + 1);  // a Float64Array, after the check above
      if (code === 0) {  // LINE: x1 y1 x2 y2 color width
        if (stroke(n[4], n[5])) {
          context.beginPath();
          context.moveTo(n[0], n[1]);
          context.lineTo(n[2], n[3]);
          context.stroke();
        }
        at += 7;
      } else if (code === 1) {  // RECT: x y w h fill stroke lineWidth radius
        if (fill(n[4])) {
          box(n[0], n[1], n[2], n[3], n[7]);
          context.fill();
        }
        if (stroke(n[5], n[6])) {
          // Dear ImGui draws the line inside the rectangle, half a unit in.
          box(n[0] + 0.5, n[1] + 0.5, n[2] - 1, n[3] - 1, n[7]);
          context.stroke();
        }
        at += 9;
      } else if (code === 2) {  // CIRCLE: x y radius fill stroke lineWidth
        if (fill(n[3])) {
          context.beginPath();
          context.arc(n[0], n[1], n[2], 0, 2 * Math.PI);
          context.fill();
        }
        if (stroke(n[4], n[5])) {
          context.beginPath();
          context.arc(n[0], n[1], n[2], 0, 2 * Math.PI);
          context.stroke();
        }
        at += 7;
      } else if (code === 3) {  // TEXT: x y size strong color text
        if (fill(n[4])) {
          context.font = ivOverlayFont(n[2], n[3]);
          write(n[0], n[1], n[2], texts[n[5]] ?? '');
        }
        at += 7;
      } else if (code === 4) {  // TAG: right top height padding radius size strong
                                // fill frame color text
        const text = texts[n[10]] ?? '';
        context.font = ivOverlayFont(n[5], n[6]);
        const width = context.measureText(text).width + 2 * n[3];
        const left = n[0] - width;
        if (fill(n[7])) {
          box(left, n[1], width, n[2], n[4]);
          context.fill();
        }
        if (stroke(n[8], 1)) {
          box(left + 0.5, n[1] + 0.5, width - 1, n[2] - 1, n[4]);
          context.stroke();
        }
        if (fill(n[9])) write(left + n[3], n[1] + (n[2] - n[5]) / 2, n[5], text);
        at += 12;
      } else {
        break;  // a code of a newer app: the rest cannot be read
      }
    }
  },

  // Callable from any thread. owner is the BrowserVideo whose canvas the
  // shapes are over. numbers points to count doubles; texts to textCount
  // pointers to UTF-8 strings. They are copied before the call returns.
  ivWebOverlayDraw__proxy: 'sync',
  ivWebOverlayDraw__sig: 'vppipi',
  ivWebOverlayDraw__deps: ['$ivVideoOf', '$ivOverlayOf', '$ivOverlayCanvas', '$ivOverlayFollow',
                           '$UTF8ToString'],
  ivWebOverlayDraw: (owner, numbers, count, texts, textCount) => {
    const video = ivVideoOf(owner);
    const layer = ivOverlayOf(video);
    // Addresses past 2 GB arrive as negative numbers.
    const first = (numbers >>> 0) / 8;
    layer.numbers = HEAPF64.slice(first, first + count);
    const list = [];
    for (let index = 0; index < textCount; ++index) {
      list.push(UTF8ToString(HEAPU32[(texts >>> 2) + index]));
    }
    layer.texts = list;
    ivOverlayCanvas(video);
    ivOverlayFollow(video, true);
  },
});
