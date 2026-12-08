#include "iv/platform/CommandLine.h"

namespace iv::platform {

// Taken as they are: the words of a terminal are UTF-8.
std::vector<std::string> CommandLine::arguments(
    const std::span<const char* const> i_argv) {
  if (i_argv.empty()) {
    return {};
  }
  return {i_argv.begin() + 1, i_argv.end()};
}

}  // namespace iv::platform
