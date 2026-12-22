// Whether a row is selected, from the runs the app says are.

/** What a Selection of view.fbs gives. */
export interface SelectionLike {
  runsLength(): number;
  runs(index: number): {first(): bigint; count(): bigint}|null;
}

/** Whether the row is in one of the runs, which are in row order. */
export function isSelected(selection: SelectionLike|null, row: bigint):
    boolean {
  if (selection === null) {
    return false;
  }
  // The first run that starts after the row.
  let low = 0;
  let high = selection.runsLength();
  while (low < high) {
    const middle = (low + high) >> 1;
    if ((selection.runs(middle)?.first() ?? 0n) <= row) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  const run = low === 0 ? null : selection.runs(low - 1);
  return run !== null && row < run.first() + run.count();
}
