// The files of a folder that a tab opens: its own files, not those of the
// folders in it, and not the hidden ones, by name. The app puts them in time
// order where it can.

/** An entry of a folder: its name, and whether it is a file. */
export interface FolderEntry {
  name: string;
  file: boolean;
}

export function folderFiles(
    folder: string, entries: readonly FolderEntry[]): string[] {
  const separator = folder.includes('\\') && !folder.includes('/') ? '\\' : '/';
  const base = folder.endsWith(separator) ? folder : folder + separator;
  return entries.filter((entry) => entry.file && !entry.name.startsWith('.'))
      .map((entry) => entry.name)
      .sort((a, b) => (a < b ? -1 : a > b ? 1 : 0))
      .map((name) => base + name);
}
