#include "BundledFonts.h"

#include <SDL3/SDL_filesystem.h>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <span>
#include <utility>

#include "iv/base/Log.h"

namespace iv::apps {
namespace {

// System fonts with Hangul, for when the bundled one is missing.
#if defined(_WIN32)
std::filesystem::path systemHangulFont() {
  // Malgun Gothic: on every Windows since Vista.
  const char* const windows = std::getenv("WINDIR");
  return std::filesystem::path(windows != nullptr ? windows : "C:\\Windows") /
         "Fonts" / "malgun.ttf";
}
#else
std::filesystem::path systemHangulFont() {
  return "/System/Library/Fonts/Supplemental/AppleGothic.ttf";
}
#endif

}  // namespace

std::expected<FontFiles, base::Error> BundledFonts::open() {
  // SDL gives the program's folder as UTF-8.
  const char* const base = SDL_GetBasePath();
  const std::filesystem::path folder =
      std::filesystem::path(
          reinterpret_cast<const char8_t*>(base != nullptr ? base : "")) /
      "assets" / "fonts";

  FontFiles files;
  const std::array<
      std::pair<std::unique_ptr<platform::MappedFile>*, const char*>, 5>
      bundled = {{
          {&files.text, "Inter-Regular.ttf"},
          {&files.textStrong, "Inter-SemiBold.ttf"},
          {&files.log, "JetBrainsMono-Regular.ttf"},
          {&files.logStrong, "JetBrainsMono-Bold.ttf"},
          {&files.icons, "lucide.ttf"},
      }};
  for (const auto& [file, name] : bundled) {
    auto opened = platform::MappedFile::open(folder / name);
    if (!opened) {
      IV_LOG_ERROR("missing bundled font: {}", opened.error().message);
      return std::unexpected(opened.error());
    }
    *file = std::move(*opened);
  }

  // The fonts of other scripts are not needed to start: without them, their
  // letters are missing.
  auto hangul = platform::MappedFile::open(folder / "NotoSansCJKkr-Hangul.otf");
  if (!hangul) {
    IV_LOG_WARNING("missing bundled font: {}", hangul.error().message);
    hangul = platform::MappedFile::open(systemHangulFont());
  }
  if (hangul) {
    files.korean = std::move(*hangul);
  } else {
    IV_LOG_WARNING("no Hangul font: {}", hangul.error().message);
  }
  auto arabic =
      platform::MappedFile::open(folder / "NotoSansArabic-Regular.ttf");
  if (arabic) {
    files.arabic = std::move(*arabic);
  } else {
    IV_LOG_WARNING("missing bundled font: {}", arabic.error().message);
  }
  return files;
}

ui::FontData BundledFonts::data(const FontFiles& i_files) {
  const auto bytesOf = [](const std::unique_ptr<platform::MappedFile>& i_file) {
    return i_file ? i_file->bytes() : std::span<const std::byte>();
  };
  return {.text = i_files.text->bytes(),
          .textStrong = i_files.textStrong->bytes(),
          .log = i_files.log->bytes(),
          .logStrong = i_files.logStrong->bytes(),
          .icons = i_files.icons->bytes(),
          .korean = bytesOf(i_files.korean),
          .arabic = bytesOf(i_files.arabic)};
}

}  // namespace iv::apps
