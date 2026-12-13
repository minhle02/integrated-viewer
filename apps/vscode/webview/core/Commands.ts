// The intents of a command from the extension. A command that only the page
// acts on, such as to focus the search field, or that needs what the page
// shows, such as to copy from the table with the focus, has none here.

import {type Intent, view} from 'ivlogcat/web';

import type {TabCommand} from '../../src/core/Protocol.js';

export function intentsOf(command: TabCommand): Intent[] {
  switch (command.kind) {
    case 'openPaths':
      return [new view.OpenPathsT(command.paths, command.arrange)];
    case 'closeFiles':
      return [new view.FilesCloseT()];
    case 'arrangeFiles':
      return [new view.FilesArrangeT()];
    case 'copy':
      return command.panel === undefined ?
          [] :
          [new view.CopySelectionT(command.panel)];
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
