/**
 * Frames, the form of everything on the pipes of the program:
 *
 *     [u32 length, little-endian] [u8 kind] [payload of that length]
 *
 * The TypeScript twin of host/Frame.h and host/FrameReader.h.
 */

const HEADER_BYTES = 5;

/** What a length above this is taken as: garbage. */
export const MAX_FRAME_BYTES = 256 * 1024 * 1024;

export interface Frame {
  /** A number, not a FrameKind: one that is not known is still a frame. */
  kind: number;
  payload: Uint8Array;
}

export function encodeFrame(kind: number, payload: Uint8Array): Uint8Array {
  if (payload.length > MAX_FRAME_BYTES) {
    throw new RangeError(
        `a payload of ${payload.length} bytes is more than a frame holds`);
  }
  const frame = new Uint8Array(HEADER_BYTES + payload.length);
  new DataView(frame.buffer).setUint32(0, payload.length, true);
  frame[4] = kind;
  frame.set(payload, HEADER_BYTES);
  return frame;
}

/** Finds the frames in a stream that arrives in any pieces. */
export class FrameReader {
  #pieces: Uint8Array[] = [];
  #have = 0;  // bytes in the pieces, less what is taken of the first
  #offset = 0;  // bytes taken of the first piece

  feed(bytes: Uint8Array): void {
    if (bytes.length > 0) {
      this.#pieces.push(bytes);
      this.#have += bytes.length;
    }
  }

  /**
   * The next whole frame, or undefined. Throws if the bytes are no frames, and
   * then on every call.
   */
  next(): Frame|undefined {
    if (this.#have < HEADER_BYTES) {
      return undefined;
    }
    const header = this.#peek(HEADER_BYTES);
    const length = new DataView(header.buffer).getUint32(0, true);
    if (length > MAX_FRAME_BYTES) {
      throw new RangeError(`a frame of ${length} bytes is garbage`);
    }
    if (this.#have < HEADER_BYTES + length) {
      return undefined;
    }
    this.#take(HEADER_BYTES);
    return {kind: header[4]!, payload: this.#take(length)};
  }

  /** Whether part of a frame is waiting for the rest. */
  midFrame(): boolean {
    return this.#have > 0;
  }

  /** A copy of the first `count` bytes, which there are. */
  #peek(count: number): Uint8Array {
    const bytes = new Uint8Array(count);
    let filled = 0;
    let offset = this.#offset;
    for (let index = 0; filled < count; ++index) {
      const part =
          this.#pieces[index]!.subarray(offset, offset + count - filled);
      bytes.set(part, filled);
      filled += part.length;
      offset = 0;
    }
    return bytes;
  }

  #take(count: number): Uint8Array {
    const bytes = this.#peek(count);
    this.#have -= count;
    let left = count;
    while (left > 0) {
      const first = this.#pieces[0]!.length - this.#offset;
      if (left < first) {
        this.#offset += left;
        break;
      }
      left -= first;
      this.#offset = 0;
      this.#pieces.shift();
    }
    return bytes;
  }
}
