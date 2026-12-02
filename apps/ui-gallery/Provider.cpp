#include "Provider.h"

#include <SDL3/SDL_filesystem.h>

#include <array>
#include <filesystem>
#include <utility>

namespace iv::gallery {
namespace {

// A macOS system font with Hangul. Korean is rare in the logs, so none is
// bundled.
constexpr const char* HANGUL_FONT =
    "/System/Library/Fonts/Supplemental/AppleGothic.ttf";

}  // namespace

std::expected<FontFiles, base::Error> Provider<FontFiles>::create() {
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
      return std::unexpected(opened.error());
    }
    *file = std::move(*opened);
  }

  auto korean = platform::MappedFile::open(HANGUL_FONT);
  if (korean) {
    files.korean = std::move(*korean);
  }
  return files;
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const bool i_visible) {
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer: UI gallery";
  settings.visible = i_visible;
  return ui::Window::create(settings);
}

}  // namespace iv::gallery
