#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h, which it needs.
#include <shellapi.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "iv/platform/CommandLine.h"

namespace iv::platform {
namespace {

struct LocalFreer {
  void operator()(wchar_t** const i_words) const { ::LocalFree(i_words); }
};

// The UTF-16 text as UTF-8. Text Windows cannot convert, such as half of a
// surrogate pair, gives the replacement character.
std::string utf8Of(const wchar_t* const i_text) {
  const int32_t size = ::WideCharToMultiByte(CP_UTF8, 0U, i_text, -1, nullptr,
                                             0, nullptr, nullptr);
  if (size <= 1) {
    return {};
  }
  std::string text(static_cast<size_t>(size), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0U, i_text, -1, text.data(), size, nullptr,
                        nullptr);
  text.resize(static_cast<size_t>(size) - 1U);  // without the ending '\0'
  return text;
}

}  // namespace

std::vector<std::string> CommandLine::arguments(
    const std::span<const char* const> i_argv) {
  int32_t count = 0;
  const std::unique_ptr<wchar_t*, LocalFreer> words(
      ::CommandLineToArgvW(::GetCommandLineW(), &count));
  if (!words) {
    // Should Windows not split it, argv is still better than nothing.
    if (i_argv.empty()) {
      return {};
    }
    return {i_argv.begin() + 1, i_argv.end()};
  }
  std::vector<std::string> arguments;
  for (int32_t index = 1; index < count; ++index) {
    arguments.push_back(utf8Of(words.get()[index]));
  }
  return arguments;
}

}  // namespace iv::platform
