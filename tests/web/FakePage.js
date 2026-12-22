// The part of a web page that SDL reads when it makes a window, for Node, which
// has none: a 1280x720 page with one canvas, #canvas, and no CSS that sizes it.
//
// A browser lays the page out in device pixels and cuts sizes down to 1/64 of
// a device pixel. So at a display scale such as 1.15, a canvas of 1 CSS pixel
// measures 73/64 device pixels, which is 0.99... CSS pixels. The fake canvas
// measures the same way.
//
// The page is only on the main thread, where SDL reads it.
addToLibrary({
  $ivFakePage__postset: 'if (!ENVIRONMENT_IS_PTHREAD) ivFakePage();',
  $ivFakePage: () => {
    const pageWidth = 1280;
    const pageHeight = 720;
    let scale = 1;

    // What SDL and Emscripten call on an element, and nothing more.
    const element = () => ({
      style: {},
      children: [],
      parentNode: null,
      nextSibling: null,
      addEventListener() {},
      removeEventListener() {},
      appendChild() {},
      removeChild() {},
      insertBefore() {},
      remove() {},
    });

    globalThis.DOMRect ??= class {
      constructor(x = 0, y = 0, width = 0, height = 0) {
        Object.assign(this, {x, y, width, height, left: x, top: y,
                             right: x + width, bottom: y + height});
      }
    };

    const laidOut = (cssPixels) =>
        Math.floor(cssPixels * scale * 64) / 64 / scale;
    const newCanvas = () => Object.assign(element(), {
      id: 'canvas',
      width: 300,
      height: 150,
      getBoundingClientRect() {
        return new DOMRect(0, 0, laidOut(this.width), laidOut(this.height));
      },
    });
    let canvas = newCanvas();

    globalThis.document = Object.assign(element(), {
      body: element(),
      documentElement: {clientWidth: pageWidth, clientHeight: pageHeight},
      createElement: () => element(),
      getElementById: (id) => (id === 'canvas' ? canvas : null),
      querySelector: (selector) => (selector === '#canvas' ? canvas : null),
    });
    globalThis.screen = {
      width: pageWidth,
      height: pageHeight,
      orientation: element(),
    };
    Object.assign(globalThis, element(), {
      innerWidth: pageWidth,
      innerHeight: pageHeight,
      matchMedia: () => element(),
    });
    Object.defineProperty(globalThis, 'devicePixelRatio', {
      get: () => scale,
      configurable: true,
    });
    globalThis.window = globalThis;
    Module['canvas'] = canvas;

    // Loads the page again, at a display scale, with or without
    // apps/web-common/CanvasScaleFix.js, which the test links as a pre-js.
    globalThis.ivFakePageLoad = (nextScale, fixed) => {
      scale = nextScale;
      canvas = newCanvas();
      if (fixed) ivFixCanvasScale(canvas);
      Module['canvas'] = canvas;
    };
  },

  ivTestLoadPage__deps: ['$ivFakePage'],
  ivTestLoadPage__proxy: 'sync',
  ivTestLoadPage__sig: 'vdi',
  ivTestLoadPage: (scale, fixed) => ivFakePageLoad(scale, fixed !== 0),
});
