#pragma once

namespace iv::integrated {

// What the app leaves when it crashes on Windows: a crash log beside the
// program, and a message box. Elsewhere it does nothing.
class CrashReport {
 public:
  // Installs the handlers. Call it first in main(). i_program names the log,
  // <i_program>_crash.log, and the box.
  static void install(const char* i_program);
  // No box from now on, for a run with no one to press it (a picture for a
  // test): a crash writes the log, then goes on to Windows, which can keep a
  // dump of it. The C runtime's own boxes (an assert, abort) write to stderr
  // instead.
  static void quiet();
};

}  // namespace iv::integrated
