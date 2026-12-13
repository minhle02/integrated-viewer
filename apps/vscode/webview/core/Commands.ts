// The intents of a command from the extension. A command that only the page
// acts on, such as to focus the search field, has none.

import {type Intent, view} from 'ivlogcat/web';

import type {TabCommand} from '../../src/core/Protocol.js';

export function intentsOf(command: TabCommand): Intent[] {
  switch (command.kind) {
    case 'openPaths':
      return [new view.OpenPathsT(command.paths, command.arrange)];
    case 'removeFile':
      return [new view.FilesRemoveT(command.index)];
    case 'arrangeFiles':
      return [new view.FilesArrangeT()];
    case 'copy':
      return [new view.CopySelectionT(command.panel)];
    case 'bookmarkRow':
      return [new view.BookmarkRowT(command.panel, BigInt(command.row))];
    case 'streamStop':
      return [new view.StreamStopT()];
    case 'saveCapture':
      return [new view.StreamSaveT()];
    case 'focusSearch':
    case 'chooseDevice':
    case 'timings':
      return [];
  }
}
