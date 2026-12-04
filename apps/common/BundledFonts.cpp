#include "BundledFonts.h"

#include <SDL3/SDL_filesystem.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <span>
#include <utility>

#include "iv/base/Log.h"

namespace iv::apps {
namespace {

// A macOS system font with Hangul. Korean is rare in the logs, so none is
// bundled.
constexpr const char* HANGUL_FONT =
    "/System/Library/Fonts/Supplemental/AppleGothic.ttf";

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

  // Expected to fail on anything but macOS: there is no bundled replacement,
  // so logging it as an error would just be noise on every other run.
  auto korean = platform::MappedFile::open(HANGUL_FONT);
  if (korean) {
    files.korean = std::move(*korean);
  } else {
    IV_LOG_DEBUG("no Hangul font available, continuing without one");
  }
  return files;
}

ui::FontData BundledFonts::data(const FontFiles& i_files) {
  const auto korean =
      i_files.korean ? i_files.korean->bytes() : std::span<const std::byte>();
  return {i_files.text->bytes(),  i_files.textStrong->bytes(),
          i_files.log->bytes(),   i_files.logStrong->bytes(),
          i_files.icons->bytes(), korean};
}

}  // namespace iv::apps
