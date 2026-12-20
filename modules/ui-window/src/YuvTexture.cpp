#include "iv/ui/YuvTexture.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include "iv/base/Log.h"
#include "iv/ui/Window.h"

namespace iv::ui {
namespace {

// What a video that has ended is multiplied with: dark, and the same in each
// color.
constexpr ImU32 DIMMED = IM_COL32(115, 115, 115, 255);
constexpr ImU32 NORMAL = IM_COL32(255, 255, 255, 255);

}  // namespace

struct YuvTexture::Texture {
  SDL_Texture* handle = nullptr;
  uint32_t width = 0U;
  uint32_t height = 0U;

  Texture() = default;
  Texture(const Texture&) = delete;
  Texture& operator=(const Texture&) = delete;
  ~Texture() { SDL_DestroyTexture(handle); }
};

YuvTexture::YuvTexture(const Window& i_window) : m_window(i_window) {}

YuvTexture::~YuvTexture() = default;

bool YuvTexture::update(const uint32_t i_width, const uint32_t i_height,
                        const std::span<const uint8_t> i_y,
                        const std::span<const uint8_t> i_u,
                        const std::span<const uint8_t> i_v) {
  if (m_texture == nullptr || i_width != m_texture->width ||
      i_height != m_texture->height) {
    m_texture.reset();
    SDL_Texture* const handle = SDL_CreateTexture(
        m_window.renderer(), SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
        static_cast<int>(i_width), static_cast<int>(i_height));
    if (handle == nullptr) {
      IV_LOG_ERROR("cannot make a texture of {}x{}: {}", i_width, i_height,
                   SDL_GetError());
      return false;
    }
    m_texture = std::make_unique<Texture>();
    m_texture->handle = handle;
    m_texture->width = i_width;
    m_texture->height = i_height;
  }
  const uint32_t chromaWidth = (i_width + 1U) / 2U;
  if (!SDL_UpdateYUVTexture(m_texture->handle, nullptr, i_y.data(),
                            static_cast<int>(i_width), i_u.data(),
                            static_cast<int>(chromaWidth), i_v.data(),
                            static_cast<int>(chromaWidth))) {
    IV_LOG_ERROR("cannot update the texture: {}", SDL_GetError());
    return false;
  }
  return true;
}

bool YuvTexture::hasPicture() const { return m_texture != nullptr; }

void YuvTexture::draw(const TextureRect& i_rect, const bool i_dimmed) const {
  if (m_texture == nullptr) {
    return;
  }
  // Dear ImGui's renderer takes an SDL texture as its texture id.
  const ImTextureID texture =
      static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(m_texture->handle));
  ImGui::GetWindowDrawList()->AddImage(
      ImTextureRef(texture), ImVec2(i_rect.x, i_rect.y),
      ImVec2(i_rect.x + i_rect.width, i_rect.y + i_rect.height), ImVec2(0, 0),
      ImVec2(1, 1), i_dimmed ? DIMMED : NORMAL);
}

}  // namespace iv::ui
