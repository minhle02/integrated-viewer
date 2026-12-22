// The items of a row's right-click menu, worded as the desktop app's
// (modules/logcat/ui/src/RowMenu.cpp), from what the app says of the menu.

import {view} from 'ivlogcat/web';

import {count} from './Words.js';

/** What view.fbs's RowMenu gives. */
export interface RowMenuLike {
  copyCount(): bigint;
  copyMost(): bigint;
  /** Only when one row is selected. */
  bookmark(): view.BookmarkChoice|null;
}

/** What a copy takes of each line, as view.fbs's CopySelection says it. */
export interface CopyChoice {
  field: view.CopyField;
  /** A filter that any of the values matches. */
  filter: boolean;
}

export interface MenuItem {
  label: string;
  /** 'menu' opens `items`, and is not chosen itself. */
  action: 'copy'|'bookmark'|'menu';
  /** For a copy. */
  copy?: CopyChoice;
  shortcut?: string;
  disabled?: boolean;
  /** A line above it. */
  separated?: boolean;
  /** The sub-menu, which has none of its own. */
  items?: MenuItem[];
}

/** The words for each field, by view.CopyField. */
const FIELD_NAMES: Record<view.CopyField, string> = {
  [view.CopyField.Line]: 'Line',
  [view.CopyField.File]: 'File name',
  [view.CopyField.Time]: 'Time',
  [view.CopyField.Pid]: 'PID',
  [view.CopyField.Tid]: 'TID',
  [view.CopyField.Level]: 'Level',
  [view.CopyField.Tag]: 'Tag',
  [view.CopyField.Message]: 'Message',
};

// The fields offered, in their order. The less used are in sub-menus.
const FIELDS =
    [view.CopyField.File, view.CopyField.Tag, view.CopyField.Message];
const MORE_FIELDS = [
  view.CopyField.Time, view.CopyField.Pid, view.CopyField.Tid,
  view.CopyField.Level,
];
// Not the level: filters choose levels with buttons, and have no box for it.
const FILTERS = [view.CopyField.Tag];
const MORE_FILTERS =
    [view.CopyField.Message, view.CopyField.Pid, view.CopyField.Tid];

/** "3 lines", or "first 10,000 lines" when a copy takes fewer. */
function linesOf(lines: bigint, most: bigint): string {
  if (lines > most) {
    return `first ${count(most)} lines`;
  }
  return `${count(lines)} ${lines === 1n ? 'line' : 'lines'}`;
}

/** A group of copies of `fields`, then a sub-menu of `more`. */
function copies(
    lines: string, fields: view.CopyField[], more: view.CopyField[],
    moreLabel: string, filter: boolean): MenuItem[] {
  const item = (field: view.CopyField): MenuItem => ({
    label: filter ? `Copy ${lines} as filter: ${FIELD_NAMES[field]}` :
                    `Copy ${lines} as: ${FIELD_NAMES[field]}`,
    action: 'copy',
    copy: {field, filter},
  });
  return [
    ...fields.map((field, index) => ({...item(field), separated: index === 0})),
    {label: moreLabel, action: 'menu', items: more.map(item)},
  ];
}

/** The items, none if nothing is selected. */
export function rowMenuItems(
    menu: RowMenuLike|null, mostBookmarks: number,
    copyKey: string): MenuItem[] {
  if (menu === null || menu.copyCount() === 0n) {
    return [];
  }
  const lines = linesOf(menu.copyCount(), menu.copyMost());
  const items: MenuItem[] = [{
    label: `Copy ${lines}`,
    action: 'copy',
    copy: {field: view.CopyField.Line, filter: false},
    shortcut: copyKey,
  }];
  const choice = menu.bookmark();
  if (choice !== null) {
    const [label, disabled] = choice === view.BookmarkChoice.Already ?
        ['Already bookmarked', true] :
        choice === view.BookmarkChoice.Full ?
        [`Bookmarks full (${count(mostBookmarks)} of ${
             count(mostBookmarks)})`,
         true] :
        // Add, or the row has not arrived yet.
        ['Bookmark line', choice !== view.BookmarkChoice.Add];
    items.push({label, action: 'bookmark', disabled, separated: true});
  }
  items.push(
      ...copies(lines, FIELDS, MORE_FIELDS, 'More fields', false),
      ...copies(lines, FILTERS, MORE_FILTERS, 'More filters', true));
  return items;
}
