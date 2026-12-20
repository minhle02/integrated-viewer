#pragma once

#include <filesystem>
#include <functional>
#include <vector>

namespace iv::platform {

// The files of the host of a remote engine, as the page's
// window.ivRemote.chooseFiles() gives them: names, which the engine at the
// other end knows. Web only, main thread only.
class RemoteFilePicker {
 public:
  using Done = std::function<void(std::vector<std::filesystem::path>)>;

  // Asks the page, and returns without waiting. i_done is called once, later,
  // with the names, or with none if there are none or the page failed.
  void choose(Done i_done);

  // Whether the page asks to choose files at start: window.ivRemote has
  // openFilesAtStart, and it is true. Any other value is false.
  static bool openFilesAtStart();
};

}  // namespace iv::platform
