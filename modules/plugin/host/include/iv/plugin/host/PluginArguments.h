#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace iv::plugin {

// The arguments that the page gave to a plugin: a file for each, in the folder
// with the name of the plugin. The name of the file is the name of the
// argument, and its content is the value. UserPlugins.js of the page checks
// them and writes them before the app starts.
class PluginArguments {
 public:
  using Values = std::map<std::string, std::string>;

  // None if the folder is empty or is not there.
  static Values read(const std::filesystem::path& i_folder,
                     std::string_view i_plugin);
};

}  // namespace iv::plugin
