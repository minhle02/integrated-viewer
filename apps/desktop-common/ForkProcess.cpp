#include "ForkProcess.h"

#include <memory>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/ProcessStarter.h"

namespace iv::desktop {
namespace {

void reportUnknownProgram() {
  IV_LOG_ERROR("cannot open a window: the program is not known");
}

}  // namespace

DesktopHost::OpenWindow ForkProcess::opener(
    std::optional<std::filesystem::path> i_adb,
    std::optional<std::string> i_title) {
  // Kept as long as the app, which holds the function.
  return [starter = std::make_shared<platform::ProcessStarter>(),
          adb = std::move(i_adb),
          title = std::move(i_title)](const std::string& i_ticket) {
    const auto program = platform::ExecutablePath::file();
    if (!program) {
      reportUnknownProgram();
      return false;
    }
    std::vector<std::string> words;
    if (adb) {
      words = {"--adb", base::PathText::utf8(*adb)};
    }
    if (title) {
      words.insert(words.end(), {"--title", *title});
    }
    words.insert(words.end(), {"--fork", i_ticket});
    return starter->start(*program, words).has_value();
  };
}

}  // namespace iv::desktop
