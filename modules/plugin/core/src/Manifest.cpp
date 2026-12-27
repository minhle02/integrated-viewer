#include "iv/plugin/core/Manifest.h"

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <toml++/toml.hpp>
#include <utility>

#include "iv/plugin/core/Asset.h"

namespace iv::plugin {
namespace {

std::unexpected<base::Error> bad(std::string i_message) {
  return std::unexpected(
      base::Error{base::ERROR_CODE_INVALID_ARGUMENT, std::move(i_message)});
}

// The keys of the old manifests, and what took their place.
struct OldKey {
  const char* old;
  const char* now;
};
constexpr std::array<OldKey, 3> OLD_KEYS{{
    {"id", "the key \"name\""},
    {"entry", "the key \"entry_point\""},
    {"api", "nothing: there is one API"},
}};

constexpr std::array<const char*, 5> KEYS{"name", "title", "entry_point",
                                          "files", "assets"};

// A list of paths in the plugin, each once, at most i_most.
std::expected<std::vector<std::string>, base::Error> pathsOf(
    const toml::table& i_table, const char* const i_key, const size_t i_most) {
  std::vector<std::string> paths;
  const toml::node* const node = i_table.get(i_key);
  if (node == nullptr) {
    return paths;
  }
  const toml::array* const array = node->as_array();
  if (array == nullptr) {
    return bad(std::format("plugin.toml: {} must be a list of paths", i_key));
  }
  for (const toml::node& element : *array) {
    const auto path = element.value<std::string>();
    if (!path || !ManifestParser::isPluginPath(*path)) {
      return bad(std::format(
          "plugin.toml: {} must be paths in the plugin, such as \"src/a.lua\"",
          i_key));
    }
    if (paths.size() == i_most ||
        std::ranges::find(paths, *path) != paths.end()) {
      return bad(
          std::format("plugin.toml: at most {} {}, each once", i_most, i_key));
    }
    paths.push_back(*path);
  }
  return paths;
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
  for (const OldKey& key : OLD_KEYS) {
    if (table.contains(key.old)) {
      return bad(
          std::format("plugin.toml: \"{}\" is gone; use {}", key.old, key.now));
    }
  }
  for (const auto& [key, value] : table) {
    if (std::ranges::find(KEYS, key.str()) == KEYS.end()) {
      return bad(std::format("plugin.toml: unknown key \"{}\"", key.str()));
    }
  }
  Manifest manifest;

  const auto name = table["name"].value<std::string>();
  if (!name) {
    return bad("plugin.toml: name is missing");
  }
  if (!isValidName(*name)) {
    return bad(std::format(
        "plugin.toml: the name \"{}\" must have lowercase letters, digits and "
        "\"-\" only",
        *name));
  }
  manifest.name = *name;
  if (const toml::node* const title = table.get("title"); title != nullptr) {
    const auto text = title->value<std::string>();
    if (!text || text->empty()) {
      return bad("plugin.toml: title must be a text");
    }
    manifest.title = *text;
  } else {
    manifest.title = manifest.name;
  }

  auto files = pathsOf(table, "files", MOST_FILES);
  if (!files) {
    return std::unexpected(files.error());
  }
  manifest.files = std::move(*files);

  const auto entry = table["entry_point"].value<std::string>();
  if (!entry) {
    return bad("plugin.toml: entry_point is missing");
  }
  if (!manifest.hasFile(*entry)) {
    return bad(std::format("plugin.toml: entry_point \"{}\" must be in files",
                           *entry));
  }
  manifest.entryPoint = *entry;

  auto assets = pathsOf(table, "assets", MOST_ASSETS);
  if (!assets) {
    return std::unexpected(assets.error());
  }
  manifest.assets = std::move(*assets);
  return manifest;
}

bool Manifest::declares(const std::string_view i_asset) const {
  return std::ranges::find(assets, i_asset) != assets.end();
}

bool Manifest::hasFile(const std::string_view i_file) const {
  return std::ranges::find(files, i_file) != files.end();
}

bool ManifestParser::isValidName(const std::string_view i_name) {
  return !i_name.empty() && std::ranges::all_of(i_name, [](const char i_char) {
    return (i_char >= 'a' && i_char <= 'z') ||
           (i_char >= '0' && i_char <= '9') || i_char == '-';
  });
}

bool ManifestParser::isPluginPath(const std::string_view i_path) {
  if (i_path.empty()) {
    return false;
  }
  size_t start = 0U;
  while (true) {
    const size_t slash = i_path.find('/', start);
    const std::string_view part = i_path.substr(
        start, slash == std::string_view::npos ? std::string_view::npos
                                               : slash - start);
    if (part.empty() || part == "." || part == "..") {
      return false;
    }
    const bool plain = std::ranges::all_of(part, [](const char i_char) {
      return (i_char >= 'a' && i_char <= 'z') ||
             (i_char >= 'A' && i_char <= 'Z') ||
             (i_char >= '0' && i_char <= '9') || i_char == '.' ||
             i_char == '_' || i_char == '-';
    });
    if (!plain) {
      return false;
    }
    if (slash == std::string_view::npos) {
      return true;
    }
    start = slash + 1U;
  }
}

}  // namespace iv::plugin
