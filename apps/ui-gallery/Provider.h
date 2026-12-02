#pragma once

// The dependency map of the gallery. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Window.h"

namespace iv::gallery {

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

// The font with Hangul, or null where there is none to use.
template <>
class Provider<platform::MappedFile> {
 public:
  static std::unique_ptr<platform::MappedFile> create();
};

// Creating a window can fail, such as where there is no display. The font may
// be null, and otherwise must outlive the window.
template <>
class Provider<ui::Window> {
 public:
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const bool i_visible, const platform::MappedFile* const i_font);
};

}  // namespace iv::gallery
