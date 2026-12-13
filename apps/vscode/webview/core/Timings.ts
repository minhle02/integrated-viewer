// How long the page takes from an input to the end of drawing it: the time of
// the wheel event to the end of the draw that shows its state. Painting is not
// counted.

const KEPT = 1000;

export class Timings {
  readonly #samples: number[] = [];
  #since: number|undefined;

  /** An input, at the time of its event. The first of a batch counts. */
  input(at: number): void {
    this.#since ??= at;
  }

  /** A draw ended now. */
  drawn(now: number): void {
    if (this.#since === undefined) {
      return;
    }
    this.#samples.push(now - this.#since);
    this.#since = undefined;
    if (this.#samples.length > KEPT) {
      this.#samples.shift();
    }
  }

  report(): string {
    const sorted = [...this.#samples].sort((a, b) => a - b);
    if (sorted.length === 0) {
      return 'no scroll measured yet: scroll the log, then ask again';
    }
    const at = (part: number) =>
        sorted[Math.min(sorted.length - 1, Math.floor(part * sorted.length))]!;
    const ms = (value: number) => `${value.toFixed(1)} ms`;
    return `scroll, from wheel to drawn, ${sorted.length} samples: median ${
        ms(at(0.5))}, p95 ${ms(at(0.95))}, worst ${ms(sorted.at(-1)!)}`;
  }
}
