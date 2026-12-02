#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <print>
#include <string_view>

#include "Gallery.h"
#include "Provider.h"

namespace iv::gallery {
namespace {

// Frames drawn before one is saved, for the layout to settle.
constexpr uint32_t FRAMES_BEFORE_SAVING = 3U;

// Shows the gallery until it is closed. With a screenshot path, instead draws
// it in a hidden window, saves it there and returns.
int32_t run(const std::optional<std::filesystem::path>& i_screenshot) {
  // Declared before the window, which reads from it for as long as it lives.
  const auto font = Provider<platform::MappedFile>::create();
  const auto window = Provider<ui::Window>::create(!i_screenshot, font.get());
  if (!window) {
    std::println(stderr, "iv_ui_gallery: {}", window.error().message);
    return EXIT_FAILURE;
  }
  Gallery gallery;
  const auto draw = [&gallery] { gallery.draw(); };

  if (!i_screenshot) {
    while ((*window)->frame(draw)) {
    }
    return EXIT_SUCCESS;
  }
  const auto wake = (*window)->waker();
  for (uint32_t frame = 0U; frame < FRAMES_BEFORE_SAVING; ++frame) {
    wake();  // a hidden window gets no input to wake it
    if (!(*window)->frame(draw)) {
      return EXIT_FAILURE;
    }
  }
  const auto saved = (*window)->saveFrame(draw, *i_screenshot);
  if (!saved) {
    std::println(stderr, "iv_ui_gallery: {}", saved.error().message);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}

}  // namespace
}  // namespace iv::gallery

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    if (argc == 1) {
      return iv::gallery::run(std::nullopt);
    }
    if (argc == 3 && std::string_view(argv[1]) == "--screenshot") {
      return iv::gallery::run(std::filesystem::path(argv[2]));
    }
    std::fputs("usage: iv_ui_gallery [--screenshot FILE.png]\n", stderr);
  } catch (const std::exception& error) {
    std::fputs("iv_ui_gallery: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_ui_gallery: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
