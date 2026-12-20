#pragma once

#include <cstdint>
#include <memory>
#include <span>

namespace iv::ui {

class Window;

// Where a texture goes, in the units of the window.
struct TextureRect {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

// A picture of a video in the planes of I420, on the graphics card: the
// renderer turns it into RGB, not the processor. It is drawn in the window that
// Dear ImGui is drawing, in the frame.
class YuvTexture {
 public:
  // i_window must outlive this object.
  explicit YuvTexture(const Window& i_window);
  // In the source, where the texture is known.
  ~YuvTexture();
  YuvTexture(const YuvTexture&) = delete;
  YuvTexture& operator=(const YuvTexture&) = delete;

  // Replaces the picture. The planes are packed, with no padding between rows:
  // the luma of i_width by i_height, and each chroma plane of half that,
  // rounded up. The texture is made again if the size changed. False if it
  // cannot be made, and then there is no picture.
  bool update(const uint32_t i_width, const uint32_t i_height,
              const std::span<const uint8_t> i_y,
              const std::span<const uint8_t> i_u,
              const std::span<const uint8_t> i_v);

  bool hasPicture() const;

  // Adds the picture to the draw list of the Dear ImGui window that is being
  // drawn. i_dimmed draws it dark, for a video that has ended.
  void draw(const TextureRect& i_rect, const bool i_dimmed) const;

 private:
  // The texture of the renderer, and its size.
  struct Texture;

  const Window& m_window;
  std::unique_ptr<Texture> m_texture;
};

}  // namespace iv::ui
