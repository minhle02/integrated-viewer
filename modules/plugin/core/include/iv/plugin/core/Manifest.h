#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"

namespace iv::plugin {

// The file plugin.toml at the top of a plugin.
struct Manifest {
  // Names the plugin everywhere: lowercase letters, digits and "-".
  std::string name;
  // What the user sees: the name if the file gives none.
  std::string title;
  // The Lua file that the host runs. One of files.
  std::string entryPoint;
  // The Lua files: paths in the plugin, such as "gen/schema.lua". require
  // loads only these.
  std::vector<std::string> files;
  // The other files that the plugin reads or copies to the device: paths in
  // the plugin, such as "assets/server.apk". The web fetches them on first
  // use.
  std::vector<std::string> assets;

  bool declares(std::string_view i_asset) const;
  bool hasFile(std::string_view i_file) const;
};

// Reads plugin.toml.
class ManifestParser {
 public:
  static std::expected<Manifest, base::Error> parse(std::string_view i_text);

  // The name has lowercase letters, digits and "-" only, and is not empty.
  static bool isValidName(std::string_view i_name);

  // A path in a plugin: parts of letters, digits, ".", "_" and "-", joined by
  // "/". No empty part, no "." or ".." part.
  static bool isPluginPath(std::string_view i_path);
};

}  // namespace iv::plugin
