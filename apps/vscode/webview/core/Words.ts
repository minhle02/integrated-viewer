// Numbers, sizes and filters in words, as the desktop app writes them
// (modules/logcat/ui/src/Format.cpp).

/** The letters of the levels, by their value in LogLevel. */
export const LEVEL_LETTERS = ['?', 'V', 'D', 'I', 'W', 'E', 'F', 'S'];

/** The levels a user can choose, from verbose to silent. */
export const CHOSEN_LEVELS = [1, 2, 3, 4, 5, 6, 7];

/** A whole number with commas between thousands. */
export function count(value: bigint|number): string {
  const digits = BigInt(value).toString();
  return digits.replace(/\B(?=(\d{3})+(?!\d))/g, ',');
}

/** Bytes as "512 B", "1.5 MB" or "12 GB". */
export function size(bytes: bigint|number): string {
  const units = ['KB', 'MB', 'GB', 'TB'];
  let value = Number(bytes);
  if (value < 1000) {
    return `${value} B`;
  }
  let unit = 0;
  do {
    value /= 1000;
    ++unit;
  } while (value >= 1000 && unit < units.length);
  return `${value < 10 ? value.toFixed(1) : value.toFixed(0)} ${
      units[unit - 1]}`;
}

/** What a Match of view.fbs gives. */
export interface MatchLike {
  pattern(): string|null;
  ignoreCase(): boolean;
}

/** What a Predicate of view.fbs gives. */
export interface PredicateLike {
  levels(): number;
  pid(): MatchLike|null;
  tid(): MatchLike|null;
  tag(): MatchLike|null;
  message(): MatchLike|null;
}

/** The levels of a set of bits, by their letters. */
export function levelsOf(bits: number): string[] {
  return CHOSEN_LEVELS.filter((level) => (bits & (1 << level)) !== 0)
      .map((level) => LEVEL_LETTERS[level]!);
}

/** "levels: W E, tag: Sync", or empty for no condition. */
export function conditions(when: PredicateLike|null): string {
  if (when === null) {
    return '';
  }
  const parts: string[] = [];
  const levels = levelsOf(when.levels());
  if (levels.length > 0) {
    parts.push(`levels: ${levels.join(' ')}`);
  }
  const fields: [string, MatchLike|null][] = [
    ['pid', when.pid()],
    ['tid', when.tid()],
    ['tag', when.tag()],
    ['message', when.message()],
  ];
  for (const [name, match] of fields) {
    if (match !== null) {
      parts.push(`${name}: ${match.pattern() ?? ''}`);
    }
  }
  return parts.join(', ');
}

/** The last part of a path. */
export function fileName(path: string): string {
  return path.split(/[\\/]/).filter((part) => part !== '').at(-1) ?? path;
}
