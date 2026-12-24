#include "WindowTitle.h"

#include <format>

namespace iv::apps {

std::string WindowTitle::of(const std::optional<std::string>& i_title,
                            const std::string_view i_app) {
  if (!i_title || i_title->empty()) {
    return std::string(i_app);
  }
  return std::format("{} — {}", *i_title, i_app);
}

}  // namespace iv::apps
