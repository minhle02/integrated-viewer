#pragma once

#include <span>
#include <string>
#include <vector>

namespace iv::platform {

// The words a program was started with, as UTF-8. Not for the web.
class CommandLine {
 public:
  /**
   * @brief The words after the program's name.
   *
   * @param[in] i_argv main()'s argv, all argc of them. On Windows they are not
   *            used: argv is in the system's code page, which cannot hold
   *            every name, so the words are read again from the UTF-16
   *            command line.
   */
  static std::vector<std::string> arguments(
      std::span<const char* const> i_argv);
};

}  // namespace iv::platform
