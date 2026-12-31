#include "TomlValues.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <sstream>
#include <variant>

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

toml::array arrayOf(const List& i_list) {
  toml::array array;
  for (const Scalar& scalar : i_list) {
    std::visit([&array](const auto& i_value) { array.push_back(i_value); },
               scalar);
  }
  return array;
}

}  // namespace

std::string TomlValues::where(const toml::parse_error& i_error) {
  return std::format("line {}, column {}: {}", i_error.source().begin.line,
                     i_error.source().begin.column, i_error.description());
}

std::vector<TomlValues::Node> TomlValues::inOrder(const toml::table& i_table) {
  std::vector<Node> nodes;
  for (const auto& [key, node] : i_table) {
    nodes.emplace_back(std::string(key.str()), &node);
  }
  std::ranges::sort(nodes, {}, [](const Node& i_node) {
    const toml::source_position& begin = i_node.second->source().begin;
    return std::pair{begin.line, begin.column};
  });
  return nodes;
}

std::optional<Scalar> TomlValues::scalarOf(const toml::node& i_node) {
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

std::optional<Record> TomlValues::recordOf(const toml::table& i_table) {
  std::vector<Field> fields;
  for (const auto& [key, node] : inOrder(i_table)) {
    std::optional<Scalar> scalar = scalarOf(*node);
    if (!scalar.has_value()) {
      return std::nullopt;
    }
    fields.emplace_back(key, std::move(*scalar));
  }
  return Record{std::move(fields)};
}

std::optional<Value> TomlValues::valueOf(const toml::node& i_node) {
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

std::string TomlValues::rawOf(toml::node& o_node) {
  if (toml::table* const table = o_node.as_table(); table != nullptr) {
    table->is_inline(true);
  }
  return formatted(o_node);
}

std::string TomlValues::keyText(const std::string_view i_key) {
  if (isBareKey(i_key)) {
    return std::string(i_key);
  }
  // A key has no multi-line form.
  return formatted(toml::value<std::string>(std::string(i_key)),
                   toml::format_flags::allow_literal_strings);
}

std::string TomlValues::valueText(const Value& i_value) {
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

std::string TomlValues::scalarText(const Scalar& i_scalar) {
  return valueText(
      std::visit([](const auto& i_value) { return Value{i_value}; }, i_scalar));
}

void TomlValues::appendFields(std::string& o_text, const Record& i_record) {
  for (const auto& [name, scalar] : i_record.fields()) {
    o_text += std::format("{} = {}\n", keyText(name), scalarText(scalar));
  }
}

}  // namespace iv::kvstorage
