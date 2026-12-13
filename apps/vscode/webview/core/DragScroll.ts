// Scrolling while a selection is dragged above or below a table's rows, as the
// desktop table does (VirtualTable.cpp): faster the farther out the pointer.

/** Rows a second at once, more for each pixel out, and never more than this. */
const SPEED = 10;
const SPEED_PER_PIXEL = 2;
const SPEED_MOST = 1000;
/** A longer frame, such as after the page sat idle, counts as this. */
const LONGEST_FRAME = 0.1;

/** How far out of the rows a point is: negative above, positive below. */
export function outside(y: number, top: number, bottom: number): number {
  return Math.min(0, y - top) + Math.max(0, y - bottom);
}

/**
 * The rows to scroll by in a frame of `seconds`, for a pointer `out` pixels out
 * of a table where `fit` rows fit. Less than a screen, so that every row
 * passed is shown.
 */
export function dragRows(out: number, seconds: number, fit: number): number {
  if (out === 0) {
    return 0;
  }
  const speed = Math.min(SPEED_MOST, SPEED + Math.abs(out) * SPEED_PER_PIXEL);
  const rows = Math.min(
      speed * Math.min(seconds, LONGEST_FRAME), Math.max(1, fit - 1));
  return out < 0 ? -rows : rows;
}
