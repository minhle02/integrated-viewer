#include "iv/platform/RoutedFileSystem.h"

#include <algorithm>
#include <utility>

namespace iv::platform {

RoutedFileSystem::RoutedFileSystem(ports::FileSystem& i_fallback)
    : m_fallback(i_fallback) {}

void RoutedFileSystem::route(std::filesystem::path i_folder,
                             ports::FileSystem& i_target) {
  m_routes.push_back({std::move(i_folder), &i_target});
}

ports::FileSystem& RoutedFileSystem::targetOf(
    const std::filesystem::path& i_path) const {
  for (const Route& route : m_routes) {
    // The folder's names must all be the path's first, and the path must go on
    // after them: the folder itself is not a file.
    const auto ends = std::ranges::mismatch(route.folder, i_path);
    if (ends.in1 == route.folder.end() && ends.in2 != i_path.end()) {
      return *route.target;
    }
  }
  return m_fallback;
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
RoutedFileSystem::open(const std::filesystem::path& i_path) {
  return targetOf(i_path).open(i_path);
}

std::expected<std::string, base::Error> RoutedFileSystem::identity(
    const std::filesystem::path& i_path) {
  return targetOf(i_path).identity(i_path);
}

}  // namespace iv::platform
