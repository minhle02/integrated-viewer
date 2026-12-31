#pragma once

#include <expected>
#include <string>
#include <string_view>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/Staging.h"

namespace iv::config {

// Reads a configuration file for the staging window.
class ImportReader {
 public:
  // An error, with the line, if the text cannot be read, or if it holds
  // nothing. The switch of each item is off.
  static std::expected<StagedContent, std::string> read(
      std::string_view i_text, const ConfigCatalog& i_catalog);
};

}  // namespace iv::config
