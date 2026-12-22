// What the status line and the search results' caption say, in words, as the
// desktop app says them: modules/logcat/ui/src/StatusLine.cpp and
// SearchPanel.cpp.

import {view} from 'ivlogcat/web';

import {count, fileName, size} from './Words.js';

/** How the search is going, in words, as the desktop app says it. */
export function searchNote(search: view.SearchSection|undefined): string {
  if (!search) {
    return '';
  }
  const hits = count(search.rows()?.rowCount() ?? 0n);
  let note = '';
  switch (search.phase()) {
    case view.SearchPhaseKind.Starting:
      note = 'Searching…';
      break;
    case view.SearchPhaseKind.Running:
      note = `${hits} matches so far, searched ${
          count(search.rowsSearched())} of ${count(search.rowsCovered())} rows`;
      break;
    case view.SearchPhaseKind.Done:
      note = `${hits} matches in ${count(search.rowsCovered())} rows`;
      break;
    case view.SearchPhaseKind.Stopped:
      note = `Search stopped: ${search.failure() ?? ''}`;
      break;
    default:
      break;
  }
  if (search.problemsLength() > 0) {
    note += `, ${count(search.problemsLength())} files could not be read`;
  }
  return note;
}

/** Words in place of the results, or none to show them. */
export function searchEmpty(search: view.SearchSection|undefined):
    string|undefined {
  const phase = search?.phase() ?? view.SearchPhaseKind.Idle;
  if (phase === view.SearchPhaseKind.Idle) {
    return 'No search yet';
  }
  const none = (search?.rows()?.rowCount() ?? 0n) === 0n;
  return none && phase === view.SearchPhaseKind.Done ? 'No matches' : undefined;
}

/** One item of the status line. */
export interface StatusItem {
  text: string;
  wrong?: boolean;
  bar?: number;
  dot?: 'live'|'paused';
}

export interface StatusInput {
  files?: view.FilesSection;
  log?: view.LogSection;
  stream?: view.StreamSection;
  notices?: view.NoticesSection;
  /** Whether the tab streams, and so says what there is to stream from. */
  streams: boolean;
}

function streamItems(input: StatusInput, items: StatusItem[]): void {
  const stream = input.stream!;
  const rows = input.log?.rows();
  const serial = stream.serial() ?? '';
  switch (stream.phase()) {
    case view.StreamPhaseKind.Starting:
      items.push({text: `Opening the log of ${serial}…`});
      return;
    case view.StreamPhaseKind.Stopped: {
      const failure = stream.failure();
      items.push(failure ? {text: `Stream stopped: ${failure}`, wrong: true} :
                           {text: 'Stream stopped'});
      break;
    }
    default:
      items.push(
          rows?.following() ?
              {text: `Streaming from ${serial}`, dot: 'live'} :
              {text: 'View paused, still capturing', dot: 'paused'});
  }
  const readError = stream.readError();
  if (readError) {
    items.push({text: `Cannot read the capture: ${readError}`, wrong: true});
  }
  items.push({text: `${count(stream.lineCount())} lines`});
  items.push({text: `${count(rows?.rowCount() ?? 0n)} shown`});
  loadBar(input, items);
  if (rows?.seeking()) {
    items.push({text: 'Finding your line…'});
  }
  if (stream.active() && rows?.following()) {
    items.push({text: 'Following the newest line'});
  }
}

function loadBar(input: StatusInput, items: StatusItem[]): void {
  const done = input.files?.loadDone() ?? null;
  if (done !== null) {
    items.push({text: `Loading, ${Math.floor(done * 100)}%`, bar: done});
  }
}

function filesItems(input: StatusInput, items: StatusItem[]): void {
  const files = input.files!;
  const rows = input.log?.rows();
  const open = files.openLength();
  items.push({text: `${count(open)} ${open === 1 ? 'file' : 'files'}`});
  const lines = files.lineCount();
  if (lines !== null) {
    items.push({text: `${count(lines)} lines`});
  }
  items.push({text: `${count(rows?.rowCount() ?? 0n)} shown`});
  if (files.phase() === view.FilesPhaseKind.Failed) {
    items.push(
        {text: `Loading stopped: ${files.failure() ?? ''}`, wrong: true});
  }
  if (files.problemsLength() > 0) {
    items.push({
      text: `${count(files.problemsLength())} could not be read: ${
          files.problems(0)?.message() ?? ''}`,
      wrong: true,
    });
  }
  loadBar(input, items);
  if (rows?.seeking()) {
    items.push({text: 'Finding your line…'});
  }
  if (rows?.following()) {
    items.push({text: 'Following the newest line'});
  }
}

function nothingOpen(input: StatusInput, items: StatusItem[]): void {
  const stream = input.stream;
  const error = stream?.devicesError() ?? null;
  if (input.streams && error) {
    items.push({text: `Cannot reach the devices: ${error}`, wrong: true});
    return;
  }
  items.push({text: 'No files open'});
  let ready = 0;
  for (let i = 0; i < (stream?.devicesLength() ?? 0); ++i) {
    ready += stream!.devices(i)?.status() === view.DeviceStatus.Ready ? 1 : 0;
  }
  if (input.streams && ready > 0) {
    items.push({text: `${ready} ${ready === 1 ? 'device' : 'devices'} ready`});
  }
}

/** What a copy of a field gives, one and several, by view.CopyField. */
const NOUNS: Record<view.CopyField, [string, string]> = {
  [view.CopyField.Line]: ['line', 'lines'],
  [view.CopyField.File]: ['file name', 'file names'],
  [view.CopyField.Time]: ['time', 'times'],
  [view.CopyField.Pid]: ['PID', 'PIDs'],
  [view.CopyField.Tid]: ['TID', 'TIDs'],
  [view.CopyField.Level]: ['level', 'levels'],
  [view.CopyField.Tag]: ['tag', 'tags'],
  [view.CopyField.Message]: ['message', 'messages'],
};

/**
 * What a copy of a field, not of whole lines, says it did. Worded as the
 * desktop app's (modules/logcat/ui/src/StatusLine.cpp).
 */
function fieldNote(notices: view.NoticesSection): string {
  const [one, several] = NOUNS[notices.copyField()];
  const values = notices.copyValues();
  const lines = count(notices.copiedLines());
  const word = values === 1n ? one : several;
  if (notices.copyFilter()) {
    if (values === 0n) {
      return `Not copied: no line has a ${one}`;
    }
    return notices.copyCut() ?
        `Copied a filter of ${count(values)} ${word}, from the first ${
            lines} selected lines` :
        `Copied a filter of ${count(values)} ${word}`;
  }
  return notices.copyCut() ?
      `Copied the ${several} of the first ${lines} selected lines` :
      `Copied ${count(values)} ${word}`;
}

function noticeItems(
    notices: view.NoticesSection|undefined, items: StatusItem[]): void {
  switch (notices?.save()) {
    case view.SaveNotice.Writing:
      items.push({text: 'Saving…'});
      break;
    case view.SaveNotice.Saved: {
      const bytes = notices.savedBytes();
      const to = fileName(notices.destination() ?? '');
      items.push({
        text: bytes === 0n ? `Saved to ${to}` : `Saved ${size(bytes)} to ${to}`,
      });
      break;
    }
    case view.SaveNotice.Failed:
      items.push(
          {text: `Not saved: ${notices.saveError() ?? ''}`, wrong: true});
      break;
    default:
      break;
  }
  const lines = notices?.copiedLines() ?? 0n;
  switch (notices?.copy()) {
    case view.CopyNotice.Collecting:
      items.push({text: 'Copying…'});
      break;
    case view.CopyNotice.Incomplete:
      items.push({text: 'Not copied: some lines could not be read'});
      break;
    case view.CopyNotice.Done:
      items.push({
        text: notices.copyField() !== view.CopyField.Line ?
            fieldNote(notices) :
            notices.copyCut() ?
            `Copied the first ${count(lines)} selected lines` :
            `Copied ${count(lines)} ${lines === 1n ? 'line' : 'lines'}`,
      });
      break;
    default:
      break;
  }
}

/** What the status line says, in order. */
export function statusItems(input: StatusInput): StatusItem[] {
  const items: StatusItem[] = [];
  const stream = input.stream;
  if (stream?.shown()) {
    streamItems(input, items);
  } else if ((input.files?.openLength() ?? 0) === 0) {
    nothingOpen(input, items);
  } else {
    filesItems(input, items);
  }
  noticeItems(input.notices, items);
  return items;
}
