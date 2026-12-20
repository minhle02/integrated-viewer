#include "iv/plugin/core/Manifest.h"

#include <algorithm>
#include <format>
#include <toml++/toml.hpp>
#include <utility>

namespace iv::plugin {
namespace {

std::unexpected<base::Error> bad(std::string i_message) {
  return std::unexpected(
      base::Error{base::ERROR_CODE_INVALID_ARGUMENT, std::move(i_message)});
}

}  // namespace

std::expected<Manifest, base::Error> ManifestParser::parse(
    const std::string_view i_text) {
  const toml::parse_result result = toml::parse(i_text);
  if (!result) {
    const toml::parse_error& error = result.error();
    return bad(std::format("plugin.toml line {}: {}", error.source().begin.line,
                           error.description()));
  }
  const toml::table& table = result.table();
  Manifest manifest;

  const auto id = table["id"].value<std::string>();
  if (!id) {
    return bad("plugin.toml: id is missing");
  }
  if (!isValidId(*id)) {
    return bad(std::format(
        "plugin.toml: the id \"{}\" must have letters, digits and \"-\" only",
        *id));
  }
  manifest.id = *id;
  manifest.name = table["name"].value_or(manifest.id);

  const auto api = table["api"].value<int64_t>();
  if (!api || *api < 1 || *api > 0xFFFF) {
    return bad("plugin.toml: api is missing, or not a number from 1");
  }
  manifest.api = static_cast<uint32_t>(*api);

  if (const toml::node* const entry = table.get("entry"); entry != nullptr) {
    const auto name = entry->value<std::string>();
    if (!name || !isPlainName(*name)) {
      return bad("plugin.toml: entry must be a file name of the folder");
    }
    manifest.entry = *name;
  }

  if (const toml::node* const files = table.get("files"); files != nullptr) {
    const toml::array* const array = files->as_array();
    if (array == nullptr) {
      return bad("plugin.toml: files must be a list of file names");
    }
    for (const toml::node& element : *array) {
      const auto name = element.value<std::string>();
      if (!name || !isPlainName(*name)) {
        return bad("plugin.toml: files must be file names of the folder");
      }
      manifest.files.push_back(*name);
    }
  }
  return manifest;
}

bool ManifestParser::isSupported(const uint32_t i_api) {
  return i_api >= 1U && i_api <= PLUGIN_API_VERSION;
}

bool ManifestParser::isValidId(const std::string_view i_id) {
  return !i_id.empty() && std::ranges::all_of(i_id, [](const char i_char) {
    return (i_char >= 'a' && i_char <= 'z') ||
           (i_char >= 'A' && i_char <= 'Z') ||
           (i_char >= '0' && i_char <= '9') || i_char == '-';
  });
}

bool ManifestParser::isPlainName(const std::string_view i_name) {
  return !i_name.empty() && i_name.find('/') == std::string_view::npos &&
         i_name.find('\\') == std::string_view::npos &&
         i_name.find("..") == std::string_view::npos;
}

}  // namespace iv::plugin
