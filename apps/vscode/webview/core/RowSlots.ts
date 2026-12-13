// Which held row each element of a table shows. Where the view is, and which
// rows are held, is the app's: this only matches the two.

/** What a RowsView of view.fbs gives. */
export interface RowsLike {
  rowCount(): bigint;
  topRow(): bigint;
  firstHeld(): bigint;
  rowsLength(): number;
}

export interface Slot {
  /** The element, from the top of the view. */
  index: number;
  /** The row's number in the table, from 0. */
  row: bigint;
  /** Its place among the rows held, or none: a placeholder. */
  held: number|undefined;
}

/** The slots of `count` elements. Past the last row there are none. */
export function rowSlots(rows: RowsLike, count: number): Slot[] {
  const slots: Slot[] = [];
  const top = rows.topRow();
  const first = rows.firstHeld();
  const held = BigInt(rows.rowsLength());
  for (let index = 0; index < count; ++index) {
    const row = top + BigInt(index);
    if (row >= rows.rowCount()) {
      break;
    }
    const at = row - first;
    slots.push({
      index,
      row,
      held: at >= 0n && at < held ? Number(at) : undefined,
    });
  }
  return slots;
}
