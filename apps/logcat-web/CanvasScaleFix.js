// SDL decides how to size its canvas by making it 1x1 and reading its CSS size.
// If that size, rounded down, is not 1, SDL takes the canvas for one that CSS
// sizes: it turns off filling the page and makes the window 0x0, for good.
// At a display scale that is not a whole number of 1/64 (1.1, 1.15, 1.2), the
// browser reads 0.99..., and the viewer shows nothing.
//
// This page does not size the canvas with CSS, so while the canvas is 1x1 its
// size is reported as 1. If CSS ever sizes the canvas, remove this fix.
//
// index.html calls it before the viewer starts. The web tests call it too:
// tests/web/CanvasScaleTest.cpp.
function ivFixCanvasScale(canvas) {
  const measure = canvas.getBoundingClientRect.bind(canvas);
  canvas.getBoundingClientRect = () => {
    const rect = measure();
    return canvas.width === 1 && canvas.height === 1
        ? new DOMRect(rect.x, rect.y, 1, 1)
        : rect;
  };
}
