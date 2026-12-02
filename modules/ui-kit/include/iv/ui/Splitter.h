#pragma once

#include <cstdint>
#include <optional>

#include "iv/ui/Look.h"

namespace iv::ui {

// Which way the two panes lie.
enum SplitterKind : uint8_t {
  // One beside the other: the line between them is upright.
  SPLITTER_KIND_SIDE_BY_SIDE = 0,
  // One above the other: the line lies flat.
  SPLITTER_KIND_STACKED,
  SPLITTER_KIND_MAX,
};

struct SplitterSpec {
  const char* id = "splitter";
  SplitterKind kind = SPLITTER_KIND_SIDE_BY_SIDE;
  // The size of the pane the splitter sizes, which the caller keeps.
  float size = 0.0F;
  float smallest = 0.0F;
  float largest = 0.0F;
  // The sized pane comes after the splitter, so dragging on shrinks it.
  bool sizesNext = false;
};

// What the widget remembers during a drag. The caller keeps it.
struct SplitterMemory {
  // The pane's size when the drag began.
  std::optional<float> start;
};

// A line between two panes that is dragged to share their space.
class Splitter {
 public:
  // The new size, while it is dragged. It takes the whole height of the space
  // left, or its whole width.
  static std::optional<float> draw(const SplitterSpec& i_spec,
                                   const Look& i_look,
                                   SplitterMemory& o_memory);
};

}  // namespace iv::ui
