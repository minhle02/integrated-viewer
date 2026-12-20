// The rules of the drop-down of recent values, apart from the page: how a value
// is cut into marked and plain parts, which row the keys choose, and what the
// empty drop-down says. The matches come from the app, in the state.

/** One value of a recent list, as the state holds it. */
export interface SuggestionData {
  text: string;
  /** 0: all of the query is in it, in order. More: the chip "Did you mean". */
  distance: number;
  /** Byte offsets, in UTF-8, of the matched characters. */
  marks: number[];
}

/** A part of a value that is all marked or all plain. */
export interface Part {
  text: string;
  marked: boolean;
}

export const EMPTY_WITH_TEXT = 'Enter or click outside to keep this value';
export const EMPTY_NO_TEXT = 'No recent values';

/** What the drop-down says when there is no row. */
export function emptyLine(query: string): string {
  return query === '' ? EMPTY_NO_TEXT : EMPTY_WITH_TEXT;
}

/** The value in parts. A character is marked if one of its bytes is. */
export function parts(text: string, marks: readonly number[]): Part[] {
  const wanted = new Set(marks);
  const found: Part[] = [];
  let offset = 0;
  const encoder = new TextEncoder();
  for (const character of text) {
    const size = encoder.encode(character).length;
    let marked = false;
    for (let byte = offset; byte < offset + size; ++byte) {
      marked ||= wanted.has(byte);
    }
    offset += size;
    const last = found[found.length - 1];
    if (last !== undefined && last.marked === marked) {
      last.text += character;
    } else {
      found.push({text: character, marked});
    }
  }
  return found;
}

/**
 * The row that a key chooses. Down goes to the first row, then on. Up goes back
 * up, and from the first row to no row, so that Enter keeps the text again.
 */
export function moved(
    selected: number|null, count: number, key: string): number|null {
  if (count === 0) {
    return null;
  }
  if (key === 'ArrowDown') {
    return selected === null ? 0 : Math.min(selected + 1, count - 1);
  }
  if (key === 'ArrowUp' && selected !== null) {
    return selected === 0 ? null : selected - 1;
  }
  return selected !== null && selected >= count ? null : selected;
}

/** How far left a drop-down must move to stay in view. */
export function shiftLeft(right: number, viewWidth: number): number {
  return Math.max(0, right - viewWidth);
}
