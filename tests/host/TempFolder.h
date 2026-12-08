#pragma once

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <system_error>

namespace iv::host {

// A folder of its own, removed with all it holds when the test ends.
class TempFolder {
 public:
  TempFolder()
      : m_path(
            std::filesystem::temp_directory_path() /
            std::format(
                "iv-host-test-{}",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    std::filesystem::create_directories(m_path);
  }
  TempFolder(const TempFolder&) = delete;
  TempFolder& operator=(const TempFolder&) = delete;
  ~TempFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

  // Writes a file under the folder, and gives its path.
  std::filesystem::path write(const std::filesystem::path& i_name,
                              const std::string& i_content) const {
    const std::filesystem::path file = m_path / i_name;
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << i_content;
    return file;
  }

 private:
  std::filesystem::path m_path;
};

// i_count logcat lines, whose messages start with i_name.
inline std::string logLines(const std::string& i_name, const int i_count) {
  std::string text;
  for (int line = 0; line < i_count; ++line) {
    text += std::format("11-29 09:21:{:02}.{:03}  1234  5678 D Tag: {} {}\n",
                        line / 1000 % 60, line % 1000, i_name, line);
  }
  return text;
}

}  // namespace iv::host
