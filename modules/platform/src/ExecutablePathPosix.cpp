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

std::optional<std::filesystem::path> ExecutablePath::folder() {
  const auto path = executable();
  if (!path) {
    return std::nullopt;
  }
  // Follows links, so that the folder is the binary's own.
  std::error_code status;
  const std::filesystem::path real = std::filesystem::canonical(*path, status);
  if (status) {
    return std::nullopt;
  }
  return real.parent_path();
}

}  // namespace iv::platform
