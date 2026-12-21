#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <cstdint>
#include <string>
#include <system_error>

#include "iv/platform/ExecutablePath.h"

namespace iv::platform {
namespace {

std::optional<std::filesystem::path> executable() {
#ifdef __APPLE__
  uint32_t size = 0U;
  ::_NSGetExecutablePath(nullptr, &size);  // says the size needed
  std::string path(size, '\0');
  if (::_NSGetExecutablePath(path.data(), &size) != 0) {
    return std::nullopt;
  }
  return std::filesystem::path(path.c_str());
#else
  return std::filesystem::path("/proc/self/exe");
#endif
}

}  // namespace

std::optional<std::filesystem::path> ExecutablePath::file() {
  const auto path = executable();
  if (!path) {
    return std::nullopt;
  }
  // Follows links, so that it is the binary itself.
  std::error_code status;
  std::filesystem::path real = std::filesystem::canonical(*path, status);
  if (status) {
    return std::nullopt;
  }
  return real;
}

std::optional<std::filesystem::path> ExecutablePath::folder() {
  return file().transform(
      [](const std::filesystem::path& i_file) { return i_file.parent_path(); });
}

}  // namespace iv::platform
