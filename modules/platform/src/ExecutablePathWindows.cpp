#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <vector>

#include "iv/platform/ExecutablePath.h"

namespace iv::platform {
namespace {

// Doubled from this until GetModuleFileNameW says it fits.
constexpr uint32_t FIRST_SIZE = 260U;
// Given up past this: Windows itself never returns more.
constexpr uint32_t LONGEST_SIZE = 1U << 16U;

}  // namespace

std::optional<std::filesystem::path> ExecutablePath::folder() {
  return file().transform(
      [](const std::filesystem::path& i_file) { return i_file.parent_path(); });
}

std::optional<std::filesystem::path> ExecutablePath::file() {
  std::vector<wchar_t> buffer(FIRST_SIZE);
  while (true) {
    const DWORD length = ::GetModuleFileNameW(
        nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0U) {
      return std::nullopt;
    }
    if (length < buffer.size()) {
      return std::filesystem::path(buffer.data(), buffer.data() + length);
    }
    if (buffer.size() >= LONGEST_SIZE) {
      return std::nullopt;  // truncated, and no longer than this is real
    }
    buffer.resize(buffer.size() * 2U);
  }
}

}  // namespace iv::platform
