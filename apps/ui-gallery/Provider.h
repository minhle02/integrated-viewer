#pragma once

// The dependency map of the gallery. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Window.h"

namespace iv::gallery {

// The font files, mapped. Dear ImGui reads them for as long as it lives, so
// they must outlive the window.
struct FontFiles {
  std::unique_ptr<platform::MappedFile> text;
  std::unique_ptr<platform::MappedFile> textStrong;
  std::unique_ptr<platform::MappedFile> log;
  std::unique_ptr<platform::MappedFile> logStrong;
  std::unique_ptr<platform::MappedFile> icons;
  // The system's font with Hangul, or null where there is none to use.
  std::unique_ptr<platform::MappedFile> korean;
};

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

// The bundled fonts, from beside the program. Fails if one is missing.
template <>
class Provider<FontFiles> {
 public:
  static std::expected<FontFiles, base::Error> create();
};

// Creating a window can fail, such as where there is no display.
template <>
class Provider<ui::Window> {
 public:
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const bool i_visible);
};

}  // namespace iv::gallery
