// The text of a cell, cut where it is highlighted. Spans count bytes, so the
// bytes are cut first and each part decoded after: no offset is converted.

/** A highlighted part, in bytes. */
export interface ByteSpan {
  offset: number;
  length: number;
}

export interface TextPart {
  text: string;
  marked: boolean;
}

/** What a cell of view.fbs gives. */
export interface CellLike {
  textArray(): Uint8Array|null;
  spansLength(): number;
  spans(index: number): {offset(): number; length(): number}|null;
}

// Bytes that are not UTF-8 become U+FFFD, as they do in the desktop app.
const decoder = new TextDecoder('utf-8');

/** The parts of the text, in order. Spans out of order or past are clipped. */
export function textParts(
    bytes: Uint8Array, spans: readonly ByteSpan[]): TextPart[] {
  const parts: TextPart[] = [];
  const add = (from: number, to: number, marked: boolean) => {
    if (to > from) {
      parts.push({text: decoder.decode(bytes.subarray(from, to)), marked});
    }
  };
  let at = 0;
  for (const span of spans) {
    const start = Math.min(Math.max(span.offset, at), bytes.length);
    const end =
        Math.min(Math.max(span.offset + span.length, start), bytes.length);
    add(at, start, false);
    add(start, end, true);
    at = end;
  }
  add(at, bytes.length, false);
  return parts;
}

export function spansOf(cell: CellLike): ByteSpan[] {
  const spans: ByteSpan[] = [];
  for (let i = 0; i < cell.spansLength(); ++i) {
    const span = cell.spans(i);
    if (span !== null) {
      spans.push({offset: span.offset(), length: span.length()});
    }
  }
  return spans;
}

/** The parts of a cell; none for a cell that is not there. */
export function cellParts(cell: CellLike|null): TextPart[] {
  const bytes = cell?.textArray();
  return cell && bytes ? textParts(bytes, spansOf(cell)) : [];
}

/** Bytes of a field that is not cut, such as the line in full. */
export function textOf(bytes: Uint8Array|null): string {
  return bytes ? decoder.decode(bytes) : '';
}
