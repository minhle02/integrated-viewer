#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace iv::logcat {

// What the app needs from the system it runs on. Each app implements it.
class Host {
 public:
  using FilesDone = std::function<void(std::vector<std::filesystem::path>)>;

  virtual ~Host() = default;

  // Lets the user choose files, without waiting for the choice. i_done is
  // called once, on the UI thread, with none if the choice was given up.
  virtual void chooseFiles(FilesDone i_done) = 0;

  // Puts text, in UTF-8, on the clipboard.
  virtual void setClipboard(const std::string& i_text) = 0;
};

}  // namespace iv::logcat
