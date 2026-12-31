#include "iv/kvstorage/TomlCodec.h"

#include <cstdint>
#include <format>
#include <optional>
#include <toml++/toml.hpp>
#include <utility>
#include <variant>

#include "TomlValues.h"
#include "iv/kvstorage/Names.h"

namespace iv::kvstorage {
namespace {

// The records of an entry, or null if it holds none, or an empty list of them.
const Records* recordsOf(const Entry& i_entry) {
  const Value* const value =
      i_entry.value.has_value() ? &i_entry.value.value() : nullptr;
  const Records* const records =
      value == nullptr ? nullptr : std::get_if<Records>(value);
  return records != nullptr && !records->empty() ? records : nullptr;
}

}  // namespace

std::expected<Section, base::Error> TomlCodec::parse(
    const std::string_view i_text) {
  toml::parse_result result = toml::parse(i_text);
  if (!result) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       TomlValues::where(result.error())});
  }
  toml::table table = std::move(result).table();

  Section section;
  for (const auto& [name, node] : TomlValues::inOrder(table)) {
    if (name == Names::versionKey()) {
      // A version that is not a whole number is no version.
      if (const toml::value<int64_t>* const version = node->as_integer();
          version != nullptr) {
        section.setVersion(version->get());
      }
      continue;
    }
    if (std::optional<Value> value = TomlValues::valueOf(*node);
        value.has_value()) {
      section.set(name, std::move(*value));
    } else {
      section.setRaw(name, TomlValues::rawOf(*table.get(name)));
    }
  }
  return section;
}

std::string TomlCodec::print(const Section& i_section) {
  std::string text;
  if (i_section.version() != 0) {
    text += std::format("{} = {}\n", Names::versionKey(), i_section.version());
  }
  // A key after a [[block]] would belong to the block, so the blocks go last.
  for (const Entry& entry : i_section.entries()) {
    if (recordsOf(entry) != nullptr) {
      continue;
    }
    text += TomlValues::keyText(entry.key);
    text += " = ";
    text += entry.value.has_value() ? TomlValues::valueText(*entry.value)
                                    : entry.raw;
    text += '\n';
  }
  for (const Entry& entry : i_section.entries()) {
    const Records* const records = recordsOf(entry);
    if (records == nullptr) {
      continue;
    }
    for (const Record& record : *records) {
      if (!text.empty()) {
        text += '\n';
      }
      text += std::format("[[{}]]\n", TomlValues::keyText(entry.key));
      TomlValues::appendFields(text, record);
    }
  }
  return text;
}

}  // namespace iv::kvstorage
