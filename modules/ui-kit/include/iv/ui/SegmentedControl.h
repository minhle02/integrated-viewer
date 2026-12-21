#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct SegmentedControlSpec {
  const char* id = "segments";
  std::span<const std::string_view> labels = {};
  uint32_t chosen = 0U;
};

// One choice of a few, side by side: a filter's kind.
class SegmentedControl {
 public:
  // How wide draw() is, to place it at the right end of a bar.
  static float width(const SegmentedControlSpec& i_spec, const Look& i_look);

  // The segment clicked, if one was and it was not the chosen one.
  static std::optional<uint32_t> draw(const SegmentedControlSpec& i_spec,
                                      const Look& i_look);
};

}  // namespace iv::ui
