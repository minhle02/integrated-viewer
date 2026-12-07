#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace iv::platform {

// A file the user picked in the browser.
struct PickedFile {
  uint32_t browserId = 0U;  // its place in the page's table of File objects
  uint64_t size = 0U;
  int64_t modifiedMs = 0;  // its lastModified, in ms since 1970
};

// The files picked in the browser, each under a made-up path, which is how the
// rest of the app knows them. Web only. Any thread may use it.
class PickedFiles {
 public:
  // The new path is /picked/<browser id>/<name>, so that the file name is the
  // one the user saw. i_name is UTF-8.
  std::filesystem::path add(const PickedFile i_file, const std::string& i_name);

  // Nothing for a path that add did not give.
  std::optional<PickedFile> find(const std::filesystem::path& i_path) const;

 private:
  mutable std::mutex m_mutex;
  std::map<std::filesystem::path, PickedFile> m_files;
};

}  // namespace iv::platform
