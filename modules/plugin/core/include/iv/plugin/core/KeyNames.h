#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace iv::plugin {

// Android's key codes by name, as the KEYCODE_ constants of KeyEvent give them,
// with no prefix: "VOLUME_UP" is 24. The table is made by
// scripts/generate_plugin_tables.py.
class KeyNames {
 public:
  static std::optional<uint32_t> codeOf(std::string_view i_name);
};

}  // namespace iv::plugin
