#pragma once

namespace iv::integrated {

// What the app leaves when it crashes on Windows: a crash log beside the
// program, and a message box. Elsewhere it does nothing.
class CrashReport {
 public:
  // Installs the handlers. Call it first in main().
  static void install();
};

}  // namespace iv::integrated
