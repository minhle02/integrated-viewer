#include "iv/kvstorage/DocumentCodec.h"

#include <format>
#include <optional>
#include <toml++/toml.hpp>
#include <utility>
#include <variant>

#include "TomlValues.h"
#include "iv/kvstorage/Names.h"

namespace iv::kvstorage {
namespace {

constexpr std::string_view FORMAT_KEY = "format";
constexpr std::string_view VERSIONS_KEY = "versions";
constexpr std::string_view SETTINGS_KEY = "settings";

base::Error invalid(std::string i_message) {
  return base::Error{base::ERROR_CODE_INVALID_ARGUMENT, std::move(i_message)};
}

int64_t numberOr(const toml::node* const i_node, const int64_t i_default) {
  const toml::value<int64_t>* const number =
      i_node == nullptr ? nullptr : i_node->as_integer();
  return number == nullptr ? i_default : number->get();
}

// Whether a node is a list of items. An empty array is a list with none.
bool isItemList(const toml::node& i_node) {
  const toml::array* const array = i_node.as_array();
  return array != nullptr && (array->empty() || array->is_array_of_tables());
}

// The scalars of a table are the fields. Its first list of tables is the rows.
Item itemOf(const toml::table& i_table) {
  Item item;
  std::vector<Field> fields;
  for (const auto& [key, node] : TomlValues::inOrder(i_table)) {
    if (std::optional<Scalar> scalar = TomlValues::scalarOf(*node)) {
      fields.emplace_back(key, std::move(*scalar));
      continue;
    }
    const toml::array* const array = node->as_array();
    if (array == nullptr || !array->is_array_of_tables() ||
        !item.rowsKey.empty()) {
      continue;
    }
    item.rowsKey = key;
    for (const toml::node& element : *array) {
      if (std::optional<Record> record =
              TomlValues::recordOf(*element.as_table())) {
        item.rows.push_back(std::move(*record));
      }
    }
  }
  item.fields = Record{std::move(fields)};
  return item;
}

SettingsTable tableOf(const std::string& i_section,
                      const toml::table& i_table) {
  SettingsTable table{.section = i_section, .values = {}};
  for (const auto& [key, node] : TomlValues::inOrder(i_table)) {
    if (key == Names::versionKey()) {
      table.values.setVersion(numberOr(node, 0));
      continue;
    }
    if (std::optional<Value> value = TomlValues::valueOf(*node)) {
      table.values.set(key, std::move(*value));
    }
  }
  return table;
}

void appendBlock(std::string& o_text, const std::string_view i_header,
                 const Record& i_record) {
  o_text += std::format("\n[[{}]]\n", i_header);
  TomlValues::appendFields(o_text, i_record);
}

void appendTable(std::string& o_text, const SettingsTable& i_table) {
  const std::string name =
      std::format("{}.{}", SETTINGS_KEY, TomlValues::keyText(i_table.section));
  o_text += std::format("\n[{}]\n", name);
  if (i_table.values.version() != 0) {
    o_text +=
        std::format("{} = {}\n", Names::versionKey(), i_table.values.version());
  }
  std::vector<std::pair<std::string, const Records*>> blocks;
  for (const Entry& entry : i_table.values.entries()) {
    if (!entry.value.has_value()) {
      continue;
    }
    const auto* const records = std::get_if<Records>(&*entry.value);
    if (records != nullptr && !records->empty()) {
      blocks.emplace_back(entry.key, records);
      continue;
    }
    o_text += std::format("{} = {}\n", TomlValues::keyText(entry.key),
                          TomlValues::valueText(*entry.value));
  }
  for (const auto& [key, records] : blocks) {
    const std::string header =
        std::format("{}.{}", name, TomlValues::keyText(key));
    for (const Record& record : *records) {
      appendBlock(o_text, header, record);
    }
  }
}

}  // namespace

std::expected<Document, base::Error> DocumentCodec::parse(
    const std::string_view i_text) {
  if (i_text.size() > MOST_BYTES) {
    return std::unexpected(invalid("the text is larger than 1 MiB"));
  }
  toml::parse_result result = toml::parse(i_text);
  if (!result) {
    return std::unexpected(invalid(TomlValues::where(result.error())));
  }
  const toml::table table = std::move(result).table();

  Document document;
  document.format = numberOr(table.get(FORMAT_KEY), 0);
  if (document.format < 1) {
    return std::unexpected(invalid(std::format(
        "not a configuration file: it has no '{} = {}'", FORMAT_KEY, FORMAT)));
  }
  if (document.format > FORMAT) {
    return std::unexpected(
        invalid("the file is from a newer version of the app"));
  }
  const toml::node* const versionsNode = table.get(VERSIONS_KEY);
  const toml::table* const versions =
      versionsNode == nullptr ? nullptr : versionsNode->as_table();
  for (const auto& [key, node] : TomlValues::inOrder(table)) {
    if (key == SETTINGS_KEY) {
      const toml::table* const settings = node->as_table();
      if (settings == nullptr) {
        continue;
      }
      for (const auto& [section, values] : TomlValues::inOrder(*settings)) {
        if (const toml::table* const found = values->as_table()) {
          document.settings.push_back(tableOf(section, *found));
        }
      }
      continue;
    }
    if (key == FORMAT_KEY || key == VERSIONS_KEY || !isItemList(*node)) {
      continue;
    }
    ItemList list{.id = key, .version = 0, .items = {}};
    if (versions != nullptr) {
      list.version = numberOr(versions->get(key), 0);
    }
    for (const toml::node& element : *node->as_array()) {
      list.items.push_back(itemOf(*element.as_table()));
    }
    document.lists.push_back(std::move(list));
  }
  return document;
}

std::string DocumentCodec::print(const Document& i_document) {
  std::string text = std::format("{} = {}\n", FORMAT_KEY, i_document.format);
  // A key after a header would belong to it, so the empty lists go first.
  for (const ItemList& list : i_document.lists) {
    if (list.items.empty()) {
      text += std::format("{} = []\n", TomlValues::keyText(list.id));
    }
  }
  std::string versions;
  for (const ItemList& list : i_document.lists) {
    if (list.version != 0) {
      versions +=
          std::format("{} = {}\n", TomlValues::keyText(list.id), list.version);
    }
  }
  if (!versions.empty()) {
    text += std::format("\n[{}]\n{}", VERSIONS_KEY, versions);
  }
  for (const ItemList& list : i_document.lists) {
    const std::string header = TomlValues::keyText(list.id);
    for (const Item& item : list.items) {
      appendBlock(text, header, item.fields);
      if (item.rowsKey.empty()) {
        continue;
      }
      const std::string rows =
          std::format("{}.{}", header, TomlValues::keyText(item.rowsKey));
      for (const Record& row : item.rows) {
        appendBlock(text, rows, row);
      }
    }
  }
  for (const SettingsTable& table : i_document.settings) {
    appendTable(text, table);
  }
  return text;
}

}  // namespace iv::kvstorage
