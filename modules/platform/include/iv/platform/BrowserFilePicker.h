#pragma once

#include <filesystem>
#include <functional>
#include <vector>

#include "iv/platform/PickedFiles.h"

namespace iv::platform {

// The browser's file chooser. What the user picks there is all the app can
// read, and only until the page is closed. Web only, main thread only.
class BrowserFilePicker {
 public:
  using Done = std::function<void(std::vector<std::filesystem::path>)>;

  // i_files must outlive this object and any choice under way.
  explicit BrowserFilePicker(PickedFiles& o_files);

  // Shows the chooser, several files at once, and returns without waiting.
  // i_done is called once, later, with the paths of the files, or with none if
  // the choice was given up. Call it soon after a click: browsers refuse to
  // show a chooser otherwise.
  void choose(Done i_done);

 private:
  PickedFiles& m_files;
};

}  // namespace iv::platform
