#include "iv/platform/PageTitle.h"

#include <cstdlib>
#include <memory>

extern "C" {

// In PageTitle.js. The title, made with malloc, or null.
char* ivWebPageTitle();

}  // extern "C"

namespace iv::platform {

std::optional<std::string> PageTitle::read() {
  const std::unique_ptr<char, decltype(&std::free)> title(ivWebPageTitle(),
                                                          &std::free);
  if (title == nullptr) {
    return std::nullopt;
  }
  return std::string(title.get());
}

}  // namespace iv::platform
