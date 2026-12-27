#pragma once

#include <optional>
#include <string_view>

namespace iv::plugin {

// The Lua modules that the app holds, for require: the FlatBuffers runtime.
class BuiltinModules {
 public:
  // The text of the file, such as "flatbuffers/builder.lua", or none.
  static std::optional<std::string_view> textOf(std::string_view i_file);
};

}  // namespace iv::plugin
