#pragma once

#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"

// Dear ImGui's type, so that users of this header need not include it.
struct ImFont;

namespace iv::ui {

// The bytes of the font files. They are not copied, so they must stay as long
// as the Dear ImGui context does.
struct FontData {
  std::span<const std::byte> text;        // Inter Regular
  std::span<const std::byte> textStrong;  // Inter SemiBold
  std::span<const std::byte> log;         // JetBrains Mono Regular
  std::span<const std::byte> logStrong;   // JetBrains Mono Bold
  std::span<const std::byte> icons;       // Lucide
  // Fonts of other scripts, for the letters the others lack. Either may be
  // empty.
  std::span<const std::byte> korean;  // Hangul
  std::span<const std::byte> arabic;
};

// A font and the size to draw it at, as Dear ImGui's PushFont takes them.
struct FontRef {
  ImFont* font = nullptr;
  float size = 0.0F;
};

struct FontSet {
  FontRef text;    // the interface; also Dear ImGui's default
  FontRef header;  // section and column headers
  FontRef log;     // log text
  FontRef logStrong;
};

class Fonts {
 public:
  // Adds the fonts to the current Dear ImGui context, before its first frame.
  // The text and header fonts also hold the icons of Icons.h.
  static std::expected<FontSet, base::Error> load(const FontData& i_data);
};

}  // namespace iv::ui
