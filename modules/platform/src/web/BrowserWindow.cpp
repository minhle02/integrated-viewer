#include "iv/platform/BrowserWindow.h"

#include <cstdlib>
#include <memory>

extern "C" {

// In BrowserWindow.js.
int ivWebOpenPage(const char* i_fragment);
int ivWebOpenUrl(const char* i_url);
// The value, made with malloc, or null.
char* ivWebTakeFragment(const char* i_key);

}  // extern "C"

namespace iv::platform {

bool BrowserWindow::openPage(const std::string& i_fragment) {
  return ivWebOpenPage(i_fragment.c_str()) != 0;
}

bool BrowserWindow::openUrl(const std::string& i_url) {
  return ivWebOpenUrl(i_url.c_str()) != 0;
}

std::optional<std::string> BrowserWindow::takeFragment(
    const std::string& i_key) {
  const std::unique_ptr<char, decltype(&std::free)> value(
      ivWebTakeFragment(i_key.c_str()), &std::free);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string(value.get());
}

}  // namespace iv::platform
