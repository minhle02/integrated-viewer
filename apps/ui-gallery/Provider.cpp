#include "Provider.h"

#include <utility>

namespace iv::gallery {
namespace {

// A macOS system font with Hangul, standing in until task 3.2 bundles a font.
constexpr const char* HANGUL_FONT =
    "/System/Library/Fonts/Supplemental/AppleGothic.ttf";

}  // namespace

std::unique_ptr<platform::MappedFile> Provider<platform::MappedFile>::create() {
  auto font = platform::MappedFile::open(HANGUL_FONT);
  return font ? std::move(*font) : nullptr;
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const bool i_visible,
                             const platform::MappedFile* const i_font) {
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer: UI gallery";
  settings.visible = i_visible;
  if (i_font != nullptr) {
    settings.extraFont = i_font->bytes();
  }
  return ui::Window::create(settings);
}

}  // namespace iv::gallery
