#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace iv::plugin {

// Icons of the Lucide font by Lucide's name, such as "volume-2". The table is
// made by scripts/generate_plugin_tables.py from the version of the font.
class IconNames {
 public:
  // The code point of the icon.
  static std::optional<uint32_t> codepointOf(std::string_view i_name);

  // The icon as UTF-8 text, for a label.
  static std::optional<std::string> glyphOf(std::string_view i_name);
};

}  // namespace iv::plugin
