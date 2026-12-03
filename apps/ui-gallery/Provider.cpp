#include "Provider.h"

namespace iv::gallery {

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const bool i_visible) {
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer: UI gallery";
  settings.visible = i_visible;
  return ui::Window::create(settings);
}

}  // namespace iv::gallery
