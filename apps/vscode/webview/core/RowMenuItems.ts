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

export interface MenuItem {
  label: string;
  action: 'copy'|'bookmark';
  shortcut?: string;
  disabled?: boolean;
  /** A line above it. */
  separated?: boolean;
}

function copyLabel(lines: bigint, most: bigint): string {
  if (lines > most) {
    return `Copy first ${count(most)} lines`;
  }
  return `Copy ${count(lines)} ${lines === 1n ? 'line' : 'lines'}`;
}

/** The items, none if nothing is selected. */
export function rowMenuItems(
    menu: RowMenuLike|null, mostBookmarks: number,
    copyKey: string): MenuItem[] {
  if (menu === null || menu.copyCount() === 0n) {
    return [];
  }
  const items: MenuItem[] = [{
    label: copyLabel(menu.copyCount(), menu.copyMost()),
    action: 'copy',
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
  return items;
}
