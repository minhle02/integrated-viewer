#include <SDL3/SDL.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_tostring.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <string>

// In FakePage.js. Loads the page again at a display scale, with
// apps/logcat-web/CanvasScaleFix.js applied (1) or not (0).
extern "C" void ivTestLoadPage(double i_scale, int i_fixed);

namespace iv::web {
namespace {

struct WindowSize {
  int width = 0;
  int height = 0;

  bool operator==(const WindowSize&) const = default;
};

// The size of the fake page.
constexpr WindowSize FAKE_PAGE_SIZE{1280, 720};

enum CanvasFix : uint8_t {
  CANVAS_FIX_OFF = 0,
  CANVAS_FIX_ON,
  CANVAS_FIX_MAX,
};

// Makes a window as Window::open does for the web app, and gives its size.
WindowSize openWindow(const double i_scale, const CanvasFix i_fix) {
  ivTestLoadPage(i_scale, i_fix == CANVAS_FIX_ON ? 1 : 0);
  REQUIRE(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window* window =
      SDL_CreateWindow("test", 800, 600,
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                           SDL_WINDOW_FILL_DOCUMENT);
  REQUIRE(window != nullptr);
  WindowSize size;
  SDL_GetWindowSize(window, &size.width, &size.height);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return size;
}

// If this fails after an update of SDL, SDL no longer needs the fix: remove
// apps/logcat-web/CanvasScaleFix.js and this test.
TEST_CASE("Without the canvas fix, SDL makes an empty window at a 1.15 scale") {
  REQUIRE(openWindow(1.0, CANVAS_FIX_OFF) == FAKE_PAGE_SIZE);
  REQUIRE(openWindow(1.15, CANVAS_FIX_OFF) == WindowSize{});
}

TEST_CASE("With the canvas fix, the window fills the page at each scale") {
  const double scale = GENERATE(1.0, 1.1, 1.15, 1.2, 1.25, 1.5, 1.75, 2.0);
  CAPTURE(scale);
  REQUIRE(openWindow(scale, CANVAS_FIX_ON) == FAKE_PAGE_SIZE);
}

}  // namespace
}  // namespace iv::web

template <>
struct Catch::StringMaker<iv::web::WindowSize> {
  static std::string convert(const iv::web::WindowSize& i_size) {
    return std::to_string(i_size.width) + "x" + std::to_string(i_size.height);
  }
};
