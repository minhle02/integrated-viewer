import * as flatbuffers from 'flatbuffers';

import {LogRecord as WireRecord, Severity} from '../generated/fb/iv/host/fb.js';

/** From fatal to verbose, as iv_logcat_host takes them. */
export type LogLevel =
    'fatal'|'error'|'warning'|'info'|'debug'|'verbose';

/** A line of the program's log. */
export interface LogRecord {
  level: LogLevel;
  time: Date;
  /** "[file:line][function] message". */
  text: string;
  /** Records lost just before this one. */
  dropped: number;
}

const LEVELS: Record<Severity, LogLevel> = {
  [Severity.Unused]: 'warning',
  [Severity.Fatal]: 'fatal',
  [Severity.Error]: 'error',
  [Severity.Warning]: 'warning',
  [Severity.Info]: 'info',
  [Severity.Debug]: 'debug',
  [Severity.Verbose]: 'verbose',
};

/** A payload of a frame of kind LogMessage, or undefined if it is not one. */
export function decodeLogRecord(payload: Uint8Array): LogRecord|undefined {
  try {
    const buffer = new flatbuffers.ByteBuffer(payload);
    if (!buffer.__has_identifier('IVLG')) {
      return undefined;
    }
    const record = WireRecord.getRootAsLogRecord(buffer);
    return {
      level: LEVELS[record.severity()] ?? 'warning',
      time: new Date(Number(record.timeMs())),
      text: record.text() ?? '',
      dropped: record.dropped(),
    };
  } catch {
    return undefined;
  }
}
