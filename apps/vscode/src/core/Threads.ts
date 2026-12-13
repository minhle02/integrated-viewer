/** The most threads the program takes. */
const MOST = 256;

/**
 * Threads for one tab's engine, by the setting `ivlogcat.threads`: `auto`, or
 * a number. Anything else counts as `auto`.
 */
export function threadsFor(setting: unknown, cores: number): number {
  if (typeof setting === 'number' && Number.isFinite(setting)) {
    return Math.min(MOST, Math.max(1, Math.round(setting)));
  }
  if (typeof setting === 'string' && /^\d+$/.test(setting.trim())) {
    return threadsFor(Number(setting), cores);
  }
  return Math.max(2, Math.min(6, cores));
}
