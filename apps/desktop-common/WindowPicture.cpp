#include "WindowPicture.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <print>
#include <string_view>
#include <thread>

#include "iv/base/Log.h"

namespace iv::desktop {
namespace {

// How long a picture of the window waits for the devices to be known.
constexpr std::chrono::seconds SCREENSHOT_PATIENCE{5};

bool fail(const char* const i_program, const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "{}: {}", i_program, i_message);
  return false;
}

}  // namespace

bool WindowPicture::save(ui::Window& o_window,
                         const mvu::Runtime<menubar::MenuBarUpdate>& i_runtime,
                         const std::filesystem::path& i_picture,
                         const std::function<void()>& i_draw,
                         const std::function<bool()>& i_setUp,
                         const char* const i_program) {
  const auto wake = o_window.waker();
  const auto deadline = std::chrono::steady_clock::now() + SCREENSHOT_PATIENCE;
  uint32_t settled = 0U;
  while (settled < 5U && std::chrono::steady_clock::now() < deadline) {
    wake();  // a hidden window gets no input to wake it
    if (!o_window.frame(i_draw)) {
      return fail(i_program, "the window was closed");
    }
    const bool known = !i_runtime.state().devices.empty() ||
                       i_runtime.state().devicesError.has_value();
    settled = known ? settled + 1U : 0U;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  IV_LOG_INFO("picture: the devices are {}",
              settled >= 5U ? "known" : "not known in time");
  // The window as it is, with or without devices.
  if (!i_setUp()) {
    return fail(i_program, "the window never became ready");
  }
  IV_LOG_INFO("picture: set up, saving it");
  const auto saved = o_window.saveFrame(i_draw, i_picture);
  IV_LOG_INFO("picture: saved: {}", saved.has_value());
  return saved ? true : fail(i_program, saved.error().message);
}

}  // namespace iv::desktop
