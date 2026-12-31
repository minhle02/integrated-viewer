#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace iv::config {

// The file that the user picked, or why there is none.
struct ChosenFile {
  std::string name;
  std::string content;
  std::string error;  // empty if there is a file
};

// A text that the user saves as a file.
struct SavedFile {
  std::string name;  // what the user is asked to keep
  std::string text;
};

// What the windows of an export and an import need from the platform.
class ConfigHost {
 public:
  // The errors of a pick that a caller tells apart.
  static constexpr std::string_view CANCELLED = "cancelled";
  static constexpr std::string_view TOO_LARGE = "too large";

  virtual ~ConfigHost() = default;

  // Asks the user for a file. i_done runs one time, now or later, on the UI
  // thread. A file of more than i_mostBytes is not read.
  virtual void chooseFile(size_t i_mostBytes,
                          std::function<void(ChosenFile)> i_done) = 0;
  // Asks where to save, or downloads the text.
  virtual void saveFile(const SavedFile& i_file) = 0;
  virtual void setClipboard(const std::string& i_text) = 0;
  // Whether the app can start again by itself.
  virtual bool canReload() const = 0;
  virtual void reload() = 0;
};

}  // namespace iv::config
