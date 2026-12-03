#pragma once

// The dependency map of the gallery. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/ui/Window.h"

namespace iv::gallery {

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

// Creating a window can fail, such as where there is no display.
template <>
class Provider<ui::Window> {
 public:
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const bool i_visible);
};

}  // namespace iv::gallery
