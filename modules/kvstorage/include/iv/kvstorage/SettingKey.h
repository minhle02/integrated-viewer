#pragma once

#include <string>

namespace iv::kvstorage {

// Where one setting is: its section and its key. The two names travel together,
// so a call cannot give them in the wrong order.
struct SettingKey {
  std::string section;
  std::string key;

  bool operator==(const SettingKey&) const = default;
};

}  // namespace iv::kvstorage
