/**
 * What a frame of the program's pipes carries. The values are those of
 * FrameKind in C++.
 */
export enum FrameKind {
  /** A Message of logcat.fbs. */
  EngineMessage = 0,
  /** A Message of virtual_files.fbs. The SDK has no use for these. */
  VirtualFileMessage = 1,
  /** A LogRecord of log.fbs, only from the program. */
  LogMessage = 2,
  /** A Message of stream.fbs. */
  StreamMessage = 3,
}
