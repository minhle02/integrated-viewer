#pragma once

#include "iv/platform/Picture.h"
#include "iv/platform/PictureSlot.h"
#include "iv/scrcpy/ui/Screen.h"
#include "iv/ui/Window.h"
#include "iv/ui/YuvTexture.h"

namespace iv::scrcpy {

// Draws the newest picture of the slot in a texture of the window.
class DesktopScreen final : public Screen {
 public:
  // Both must outlive this object.
  DesktopScreen(platform::PictureSlot& o_slot, const ui::Window& i_window);

  void draw(const Rect& i_rect, bool i_dimmed) override;
  void hide() override;

  // Whether a picture has been shown.
  bool hasPicture() const { return m_texture.hasPicture(); }

 private:
  platform::PictureSlot& m_slot;
  ui::YuvTexture m_texture;
  platform::Picture m_picture;
};

}  // namespace iv::scrcpy
