/**
 * A path as the module takes it. The module knows only "/" between the parts of
 * a path, so a path of Windows is given with those. In any other path a "\" is
 * a letter of a name, and stays.
 */
export function withSlashes(path: string): string {
  return /^([A-Za-z]:[\\/]|\\\\)/.test(path) ? path.replaceAll('\\', '/') : path;
}
