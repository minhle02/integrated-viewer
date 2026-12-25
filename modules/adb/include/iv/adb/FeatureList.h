#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iv::adb {

// The answer of the service "host-serial:SERIAL:features": 4 hex digits of
// length, then the features of the device, apart with commas, such as
// "shell_v2,cmd". It does no I/O.
class FeatureList {
 public:
  // The feature of shell protocol 2: stdout, stderr and the exit code apart.
  static constexpr std::string_view SHELL_V2 = "shell_v2";

  // The features in i_text, the data that came after OKAY. Nothing while the
  // answer is not whole.
  static std::optional<std::vector<std::string>> parse(std::string_view i_text);
};

}  // namespace iv::adb
