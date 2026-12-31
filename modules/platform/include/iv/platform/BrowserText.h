#pragma once

#include <cstddef>
#include <functional>
#include <string>

namespace iv::platform {

// Small files as whole texts in the browser: a pick, a download, and a reload
// of the page. Web only, main thread only.
class BrowserText {
 public:
  // The file that was picked. error is empty, "cancelled", "too large" or why
  // the file could not be read.
  struct Picked {
    std::string name;
    std::string content;
    std::string error;
  };
  using Done = std::function<void(Picked)>;

  struct Download {
    std::string name;  // of the file
    std::string text;
  };

  // Shows the file chooser and returns without waiting. i_done is called once,
  // later. With no click of the user just before, the answer is "cancelled",
  // as a browser shows no chooser then. A file of more than i_mostBytes is not
  // read.
  static void pick(size_t i_mostBytes, Done i_done);
  // Downloads the text as a file.
  static void download(const Download& i_file);
  static void reloadPage();
};

}  // namespace iv::platform
