#include <SDL3/SDL.h>
#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "iv/ui/Window.h"
#include "iv/ui/YuvTexture.h"

namespace iv::ui {
namespace {

constexpr uint32_t SIZE = 64U;
constexpr float WINDOW = 200.0F;

// A picture whose left half is white and whose right half is black.
struct Halves {
  std::vector<uint8_t> y = std::vector<uint8_t>(size_t{SIZE} * SIZE);
  std::vector<uint8_t> u = std::vector<uint8_t>(size_t{SIZE} * SIZE / 4U, 128U);
  std::vector<uint8_t> v = std::vector<uint8_t>(size_t{SIZE} * SIZE / 4U, 128U);

  Halves() {
    for (uint32_t row = 0U; row < SIZE; ++row) {
      for (uint32_t column = 0U; column < SIZE; ++column) {
        y[row * SIZE + column] = column < SIZE / 2U ? 235U : 16U;
      }
    }
  }
};

// The red of the pixel at (i_x, i_y) of the window, in the saved picture.
uint8_t redAt(SDL_Surface& i_picture, const float i_x, const float i_y) {
  const float scale = static_cast<float>(i_picture.w) / WINDOW;
  uint8_t red = 0U;
  uint8_t green = 0U;
  uint8_t blue = 0U;
  uint8_t alpha = 0U;
  SDL_ReadSurfacePixel(&i_picture, static_cast<int>(i_x * scale),
                       static_cast<int>(i_y * scale), &red, &green, &blue,
                       &alpha);
  return red;
}

std::filesystem::path save(Window& o_window, const YuvTexture& i_texture,
                           const bool i_dimmed, const char* const i_name) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / i_name;
  const auto saved = o_window.saveFrame(
      [&] {
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(WINDOW, WINDOW));
        ImGui::Begin(
            "picture", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
        i_texture.draw({20.0F, 20.0F, 128.0F, 128.0F}, i_dimmed);
        ImGui::End();
      },
      path);
  REQUIRE(saved.has_value());
  return path;
}

}  // namespace

TEST_CASE("YuvTexture: draws the picture where it is told to") {
  WindowSettings settings;
  settings.title = "yuv";
  settings.width = static_cast<uint32_t>(WINDOW);
  settings.height = static_cast<uint32_t>(WINDOW);
  settings.visible = false;
  auto window = Window::create(settings);
  REQUIRE(window.has_value());

  YuvTexture texture(**window);
  CHECK_FALSE(texture.hasPicture());
  const Halves halves;
  REQUIRE(texture.update(SIZE, SIZE, halves.y, halves.u, halves.v));
  CHECK(texture.hasPicture());

  const auto path = save(**window, texture, false, "iv_yuv_texture.png");
  SDL_Surface* const picture = SDL_LoadPNG(path.string().c_str());
  REQUIRE(picture != nullptr);
  CHECK(redAt(*picture, 50.0F, 80.0F) > 200U);  // left half: white
  CHECK(redAt(*picture, 120.0F, 80.0F) < 40U);  // right half: black
  CHECK(redAt(*picture, 5.0F, 80.0F) < 40U);    // outside: the window's
  SDL_DestroySurface(picture);
  std::filesystem::remove(path);
}

TEST_CASE("YuvTexture: a dimmed picture is darker") {
  WindowSettings settings;
  settings.title = "yuv";
  settings.width = static_cast<uint32_t>(WINDOW);
  settings.height = static_cast<uint32_t>(WINDOW);
  settings.visible = false;
  auto window = Window::create(settings);
  REQUIRE(window.has_value());
  YuvTexture texture(**window);
  const Halves halves;
  REQUIRE(texture.update(SIZE, SIZE, halves.y, halves.u, halves.v));

  const auto path = save(**window, texture, true, "iv_yuv_texture_dim.png");
  SDL_Surface* const picture = SDL_LoadPNG(path.string().c_str());
  REQUIRE(picture != nullptr);
  const uint8_t red = redAt(*picture, 50.0F, 80.0F);
  CHECK(red > 90U);
  CHECK(red < 140U);
  SDL_DestroySurface(picture);
  std::filesystem::remove(path);
}

TEST_CASE("YuvTexture: a picture of another size makes the texture again") {
  WindowSettings settings;
  settings.title = "yuv";
  settings.visible = false;
  auto window = Window::create(settings);
  REQUIRE(window.has_value());
  YuvTexture texture(**window);
  const Halves halves;
  REQUIRE(texture.update(SIZE, SIZE, halves.y, halves.u, halves.v));
  const std::vector<uint8_t> luma(size_t{16U} * 8U, 100U);
  const std::vector<uint8_t> chroma(size_t{8U} * 4U, 128U);
  CHECK(texture.update(16U, 8U, luma, chroma, chroma));
}

}  // namespace iv::ui
