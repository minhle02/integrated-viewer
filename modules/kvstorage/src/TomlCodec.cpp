#include "iv/kvstorage/TomlCodec.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <sstream>
#include <toml++/toml.hpp>
#include <utility>
#include <variant>
#include <vector>

#include "iv/kvstorage/Names.h"

namespace iv::kvstorage {
namespace {

// A key is bare if TOML allows it so. Names::isKey is the narrower rule for
// the keys that a feature makes. A file may hold others.
bool isBareKey(const std::string_view i_key) {
  return !i_key.empty() && std::ranges::all_of(i_key, [](const char i_char) {
    return (i_char >= 'a' && i_char <= 'z') ||
           (i_char >= 'A' && i_char <= 'Z') ||
           (i_char >= '0' && i_char <= '9') || i_char == '_' || i_char == '-';
  });
}

std::string formatted(const toml::node& i_node,
                      const toml::format_flags i_flags) {
  std::ostringstream stream;
  stream << toml::toml_formatter{i_node, i_flags};
  return stream.str();
}

std::string formatted(const toml::node& i_node) {
  return formatted(i_node, toml::toml_formatter::default_flags);
}

std::optional<Scalar> scalarOf(const toml::node& i_node) {
  switch (i_node.type()) {
    case toml::node_type::boolean:
      return Scalar{i_node.as_boolean()->get()};
    case toml::node_type::integer:
      return Scalar{i_node.as_integer()->get()};
    case toml::node_type::floating_point:
      return Scalar{i_node.as_floating_point()->get()};
    case toml::node_type::string:
      return Scalar{i_node.as_string()->get()};
    default:
      return std::nullopt;
  }
}

// A table that holds scalars only. Else none.
std::optional<Record> recordOf(const toml::table& i_table) {
  std::vector<Field> fields;
  for (const auto& [key, node] : i_table) {
    std::optional<Scalar> scalar = scalarOf(node);
    if (!scalar.has_value()) {
      return std::nullopt;
    }
    fields.emplace_back(std::string(key.str()), std::move(*scalar));
  }
  // The table is in the order of its keys. The order of the text is in the
  // places of the values.
  std::ranges::sort(fields, {}, [&i_table](const Field& i_field) {
    const toml::source_position& begin =
        i_table.get(i_field.first)->source().begin;
    return std::pair{begin.line, begin.column};
  });
  return Record{std::move(fields)};
}

std::optional<Value> valueOf(const toml::node& i_node) {
  if (const toml::array* const array = i_node.as_array(); array != nullptr) {
    if (array->is_array_of_tables()) {
      Records records;
      for (const toml::node& element : *array) {
        std::optional<Record> record = recordOf(*element.as_table());
        if (!record.has_value()) {
          return std::nullopt;
        }
        records.push_back(std::move(*record));
      }
      return Value{std::move(records)};
    }
    List list;
    for (const toml::node& element : *array) {
      std::optional<Scalar> scalar = scalarOf(element);
      if (!scalar.has_value()) {
        return std::nullopt;
      }
      list.push_back(std::move(*scalar));
    }
    return Value{std::move(list)};
  }
  std::optional<Scalar> scalar = scalarOf(i_node);
  if (!scalar.has_value()) {
    return std::nullopt;
  }
  return std::visit([](auto&& i_value) { return Value{i_value}; }, *scalar);
}

// The text of a value that a Value cannot hold. A table is written in one
// line, so that it stays a value of its key.
std::string rawOf(toml::node& o_node) {
  if (toml::table* const table = o_node.as_table(); table != nullptr) {
    table->is_inline(true);
  }
  return formatted(o_node);
}

toml::array arrayOf(const List& i_list) {
  toml::array array;
  for (const Scalar& scalar : i_list) {
    std::visit([&array](const auto& i_value) { array.push_back(i_value); },
               scalar);
  }
  return array;
}

std::string keyText(const std::string_view i_key) {
  if (isBareKey(i_key)) {
    return std::string(i_key);
  }
  // A key has no multi-line form.
  return formatted(toml::value<std::string>(std::string(i_key)),
                   toml::format_flags::allow_literal_strings);
}

std::string valueText(const Value& i_value) {
  if (const bool* const flag = std::get_if<bool>(&i_value); flag != nullptr) {
    return *flag ? "true" : "false";
  }
  if (const int64_t* const number = std::get_if<int64_t>(&i_value);
      number != nullptr) {
    return std::to_string(*number);
  }
  if (const double* const number = std::get_if<double>(&i_value);
      number != nullptr) {
    return formatted(toml::value<double>(*number));
  }
  if (const std::string* const text = std::get_if<std::string>(&i_value);
      text != nullptr) {
    return formatted(toml::value<std::string>(*text));
  }
  if (const List* const list = std::get_if<List>(&i_value); list != nullptr) {
    return formatted(arrayOf(*list));
  }
  // No record: an empty list of records is an empty list.
  return "[]";
}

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
    const toml::parse_error& error = result.error();
    return std::unexpected(base::Error{
        base::ERROR_CODE_INVALID_ARGUMENT,
        std::format("line {}, column {}: {}", error.source().begin.line,
                    error.source().begin.column, error.description())});
  }
  toml::table table = std::move(result).table();

  // The table is in the order of its keys. The order of the text is in the
  // places of the values.
  std::vector<std::pair<const toml::key*, toml::node*>> nodes;
  for (auto&& [key, node] : table) {
    nodes.emplace_back(&key, &node);
  }
  std::ranges::sort(nodes, [](const auto& i_left, const auto& i_right) {
    const toml::source_position& left = i_left.second->source().begin;
    const toml::source_position& right = i_right.second->source().begin;
    return left.line != right.line ? left.line < right.line
                                   : left.column < right.column;
  });

  Section section;
  for (const auto& [key, node] : nodes) {
    const std::string name(key->str());
    if (name == Names::versionKey()) {
      // A version that is not a whole number is no version.
      if (const toml::value<int64_t>* const version = node->as_integer();
          version != nullptr) {
        section.setVersion(version->get());
      }
      continue;
    }
    if (std::optional<Value> value = valueOf(*node); value.has_value()) {
      section.set(name, std::move(*value));
    } else {
      section.setRaw(name, rawOf(*node));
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
    text += keyText(entry.key);
    text += " = ";
    text += entry.value.has_value() ? valueText(*entry.value) : entry.raw;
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
      text += std::format("[[{}]]\n", keyText(entry.key));
      for (const auto& [name, scalar] : record.fields()) {
        text += keyText(name);
        text += " = ";
        text += valueText(std::visit(
            [](const auto& i_scalar) { return Value{i_scalar}; }, scalar));
        text += '\n';
      }
    }
  }
  return text;
}

}  // namespace iv::kvstorage
