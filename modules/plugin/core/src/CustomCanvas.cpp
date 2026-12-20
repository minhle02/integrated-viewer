#include "iv/plugin/core/CustomCanvas.h"

#include <array>

namespace iv::plugin {
namespace {

constexpr auto NAMES = std::to_array<std::string_view>(
    {"table", "panel",    "bar",    "raised",   "line",   "strong", "hover",
     "text",  "dim",      "faint",  "selected", "focus",  "accent", "on-accent",
     "hit",   "hit-text", "red",    "orange",   "yellow", "olive",  "green",
     "teal",  "blue",     "violet", "pink",     "brown"});
static_assert(NAMES.size() == PAINT_COLOR_MAX);

}  // namespace

std::optional<PaintColor> PaintColors::named(const std::string_view i_name) {
  for (size_t index = 0U; index < NAMES.size(); ++index) {
    if (NAMES.at(index) == i_name) {
      return static_cast<PaintColor>(index);
    }
  }
  return std::nullopt;
}

}  // namespace iv::plugin
