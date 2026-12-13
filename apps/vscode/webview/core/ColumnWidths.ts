// The widths of a table's columns once the user has dragged one: each fixed
// column in pixels, and the message taking the rest, as the desktop table.

/** The narrowest a column is dragged to, as NARROWEST_COLUMN on desktop. */
export const NARROWEST_COLUMN = 16;

/** A column dragged by `moved` pixels from `width`. */
export function dragged(width: number, moved: number): number {
  return Math.max(NARROWEST_COLUMN, Math.round(width + moved));
}

/** The fixed columns in pixels, then the last, which takes the rest. */
export function template(widths: readonly number[]): string {
  return [...widths.map((width) => `${width}px`), 'minmax(0, 1fr)'].join(' ');
}
