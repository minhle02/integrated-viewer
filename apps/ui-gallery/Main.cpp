#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string_view>

#include "BundledFonts.h"
#include "Gallery.h"
#include "Provider.h"
#include "iv/base/Log.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::gallery {
namespace {

// Frames drawn before one is saved, for the layout to settle.
constexpr uint32_t FRAMES_BEFORE_SAVING = 3U;

struct Options {
  // Where to save one frame, drawn in a hidden window. Without it the gallery
  // is shown until closed.
  std::optional<std::filesystem::path> screenshot;
  std::optional<ui::ThemeId> theme;  // empty: the system's
  GalleryPage page = GALLERY_PAGE_TOKENS;
  bool dialog = false;
  bool menu = false;
};

int32_t fail(const base::Error& i_error) {
  std::println(stderr, "iv_ui_gallery: {}", i_error.message);
  return EXIT_FAILURE;
}

int32_t run(const Options& i_options) {
  // Declared before the window, which reads from them for as long as it lives.
  const auto files = apps::BundledFonts::open();
  if (!files) {
    return fail(files.error());
  }
  const auto window = Provider<ui::Window>::create(!i_options.screenshot);
  if (!window) {
    return fail(window.error());
  }
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*files));
  if (!fonts) {
    return fail(fonts.error());
  }
  ui::Window& screen = **window;
  Gallery gallery(*fonts, i_options.theme, i_options.page);
  if (i_options.dialog) {
    gallery.openDialog();
  }
  if (i_options.menu) {
    gallery.openMenu();
  }
  const auto draw = [&gallery, &screen] {
    gallery.draw(screen.systemPrefersDark());
  };

  const auto wake = screen.waker();
  if (!i_options.screenshot) {
    while (screen.frame(draw)) {
      if (gallery.animating()) {
        wake();
      }
    }
    return EXIT_SUCCESS;
  }
  for (uint32_t frame = 0U; frame < FRAMES_BEFORE_SAVING; ++frame) {
    wake();  // a hidden window gets no input to wake it
    if (!screen.frame(draw)) {
      return EXIT_FAILURE;
    }
  }
  const auto saved = screen.saveFrame(draw, *i_options.screenshot);
  return saved ? EXIT_SUCCESS : fail(saved.error());
}

// Nothing, or --screenshot, a file, and optionally the theme and the page.
std::optional<Options> parse(const std::span<const char* const> i_arguments) {
  Options options;
  if (i_arguments.empty()) {
    return options;
  }
  if (i_arguments.size() < 2U ||
      std::string_view(i_arguments[0]) != "--screenshot") {
    return std::nullopt;
  }
  options.screenshot = i_arguments[1];
  for (const std::string_view word : i_arguments.subspan(2U)) {
    if (word == "dark") {
      options.theme = ui::THEME_ID_GRAPHITE_DARK;
    } else if (word == "light") {
      options.theme = ui::THEME_ID_GRAPHITE_LIGHT;
    } else if (const auto theme = ui::Theme::find(word)) {
      options.theme = theme;
    } else if (word == "table") {
      options.page = GALLERY_PAGE_TABLE;
    } else if (word == "components") {
      options.page = GALLERY_PAGE_COMPONENTS;
    } else if (word == "dialog") {
      options.page = GALLERY_PAGE_COMPONENTS;
      options.dialog = true;
    } else if (word == "menu") {
      options.page = GALLERY_PAGE_COMPONENTS;
      options.menu = true;
    } else {
      return std::nullopt;
    }
  }
  return options;
}

}  // namespace
}  // namespace iv::gallery

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    const auto options = iv::gallery::parse({argv + 1, argv + argc});
    if (options) {
      return iv::gallery::run(*options);
    }
    std::fputs(
        "usage: iv_ui_gallery [--screenshot FILE.png [dark|light|THEME] "
        "[table|components|dialog|menu]]\n",
        stderr);
  } catch (const std::exception& error) {
    // Logging might itself throw (formatting, allocation); nothing may escape
    // main(), so that is swallowed and fputs, which cannot throw, is kept as
    // the guaranteed path.
    try {
      IV_LOG_FATAL("{}", error.what());
    } catch (...) {
      std::fputs("(not logged) ", stderr);
    }
    std::fputs("iv_ui_gallery: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    try {
      IV_LOG_FATAL("unknown error");
    } catch (...) {
      std::fputs("(not logged) ", stderr);
    }
    std::fputs("iv_ui_gallery: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
