#include <emscripten/emscripten.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>

#include "WebApp.h"
#include "iv/base/Log.h"

namespace iv::web {
namespace {

// fputs is used because it cannot throw. The page shows what is printed.
void report(const char* const i_message) {
  // Logging might itself throw (formatting, allocation); callers of report()
  // must not throw either, so that is swallowed and fputs is kept as the
  // guaranteed path.
  try {
    IV_LOG_FATAL("{}", i_message);
  } catch (...) {
    std::fputs("(not logged) ", stderr);
  }
  std::fputs("iv_logcat_web: ", stderr);
  std::fputs(i_message, stderr);
  std::fputs("\n", stderr);
}

void tick(void* const o_app) {
  // Nothing may escape into the browser's loop.
  try {
    static_cast<WebApp*>(o_app)->tick();
  } catch (const std::exception& error) {
    report(error.what());
  } catch (...) {
    report("unknown error");
  }
}

int32_t run() {
  auto app = WebApp::create();
  if (!app) {
    report(app.error().message.c_str());
    return EXIT_FAILURE;
  }
  // 0 is one call per animation frame. false lets main() return, and the app,
  // given up here, lives as long as the page.
  emscripten_set_main_loop_arg(tick, app->release(), 0, false);
  return EXIT_SUCCESS;
}

}  // namespace
}  // namespace iv::web

// `int` appears only because the language requires it for main().
int main() {
  // Nothing may escape main().
  try {
    return iv::web::run();
  } catch (const std::exception& error) {
    iv::web::report(error.what());
  } catch (...) {
    iv::web::report("unknown error");
  }
  return EXIT_FAILURE;
}
