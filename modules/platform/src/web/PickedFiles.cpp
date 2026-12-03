#include "iv/platform/PickedFiles.h"

namespace iv::platform {

std::filesystem::path PickedFiles::add(const PickedFile i_file,
                                       const std::string& i_name) {
  const std::u8string name(i_name.begin(), i_name.end());
  std::filesystem::path path = std::filesystem::path("/picked") /
                               std::to_string(i_file.browserId) /
                               std::filesystem::path(name);
  const std::lock_guard lock(m_mutex);
  m_files.insert_or_assign(path, i_file);
  return path;
}

std::optional<PickedFile> PickedFiles::find(
    const std::filesystem::path& i_path) const {
  const std::lock_guard lock(m_mutex);
  const auto found = m_files.find(i_path);
  if (found == m_files.end()) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace iv::platform
