#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"

namespace iv::plugin {

// The plugin API that this app has.
constexpr uint32_t PLUGIN_API_VERSION = 1U;

struct Manifest {
  std::string id;
  std::string name;  // the card's title: the id if the file gives none
  uint32_t api = 0U;
  std::string entry = "panel.lua";
  // The files of the plugin, for a web server that cannot list a folder.
  std::vector<std::string> files;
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
};

}  // namespace iv::plugin
