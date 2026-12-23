#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"

namespace iv::plugin {

// The plugin API that this app has.
constexpr uint32_t PLUGIN_API_VERSION = 2U;

struct Manifest {
  std::string id;
  std::string name;  // the card's title: the id if the file gives none
  uint32_t api = 0U;
  std::string entry = "panel.lua";
  // The files of the plugin, for a web server that cannot list a folder.
  std::vector<std::string> files;
  // The files that the plugin reads or copies to the device (API 2): paths in
  // its folder, such as "assets/server.apk". The web fetches them on first
  // use.
  std::vector<std::string> assets;

  bool declares(std::string_view i_asset) const;
};

// Reads plugin.toml.
class ManifestParser {
 public:
  static std::expected<Manifest, base::Error> parse(std::string_view i_text);

  // Whether a plugin that needs i_api can run in this app.
  static bool isSupported(uint32_t i_api);

  // The id has letters, digits and "-" only, and is not empty.
  static bool isValidId(std::string_view i_id);

  // A file of a plugin's own folder: a name with no "/", "\" or "..", ending in
  // ".lua" or any other, but not empty.
  static bool isPlainName(std::string_view i_name);

  // A path in a plugin's folder: parts of letters, digits, ".", "_" and "-",
  // joined by "/". No empty part, no "." or ".." part.
  static bool isAssetPath(std::string_view i_path);
};

}  // namespace iv::plugin
