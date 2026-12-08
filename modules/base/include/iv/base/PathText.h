#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace iv::base {

// Paths as UTF-8 text, the same on every system. On Windows, path::string()
// and a path made from a std::string use the system's code page instead: a
// name in Korean is then garbled, or string() throws.
class PathText {
 public:
  // The path as UTF-8, for messages, logs and the UI.
  static std::string utf8(const std::filesystem::path& i_path) {
    const std::u8string text = i_path.u8string();
    return {text.begin(), text.end()};
  }

  // The path that the UTF-8 text names.
  static std::filesystem::path fromUtf8(const std::string_view i_text) {
    return {std::u8string(i_text.begin(), i_text.end())};
  }
};

}  // namespace iv::base
