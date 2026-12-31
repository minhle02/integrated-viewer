#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/ConfigHost.h"

namespace iv::config {

inline kvstorage::Record record(std::vector<kvstorage::Field> i_fields) {
  return kvstorage::Record{std::move(i_fields)};
}

// A list with the items in memory, and one settings key, ui.theme theme. It
// knows the fields "name" and "on" of an item, and "name" of a row.
struct FakeCatalog {
  std::vector<kvstorage::Item> items;
  std::vector<kvstorage::Item> added;
  std::vector<kvstorage::Item> put;
  bool replaced = false;
  size_t room = 10U;

  static kvstorage::Item item(const std::string& i_name, const size_t i_rows) {
    kvstorage::Item item{.fields = record({{"name", i_name}, {"on", true}}),
                         .rowsKey = i_rows == 0U ? "" : "filters",
                         .rows = {}};
    for (size_t at = 0U; at < i_rows; ++at) {
      item.rows.push_back(record({{"name", std::to_string(at)}}));
    }
    return item;
  }

  ConfigCatalog catalog() {
    ConfigCatalog catalog;
    catalog.lists.push_back(
        {.id = "filter-sets",
         .title = "Filter sets",
         .note = "All sets",
         .rowsKey = "filters",
         .labelKey = "name",
         .switchKey = "on",
         .version = 3,
         .rowsRenamed = true,
         .uniqueNames = true,
         .mayBeEmpty = false,
         .items = [this] { return items; },
         .clean =
             [](const kvstorage::Item& i_item, int64_t) {
               std::vector<kvstorage::Field> fields;
               for (const kvstorage::Field& field : i_item.fields.fields()) {
                 if (field.first == "name" || field.first == "on") {
                   fields.push_back(field);
                 }
               }
               kvstorage::Item out = i_item;
               out.fields = kvstorage::Record{std::move(fields)};
               return out;
             },
         .describe =
             [](const kvstorage::Record&) { return RowText{"+", "row"}; },
         .room = [this] { return room; },
         .add =
             [this](std::vector<kvstorage::Item> i_items) {
               added = std::move(i_items);
             },
         .put =
             [this](std::vector<kvstorage::Item> i_items,
                    const bool i_replaceAll) {
               put = std::move(i_items);
               replaced = i_replaceAll;
             }});
    catalog.settings.push_back(
        {.title = "Appearance",
         .note = "Theme",
         .version = 1,
         .sections =
             [] { return std::vector<SectionKeys>{{"ui.theme", {"theme"}}}; },
         .allows =
             [](const kvstorage::SettingKey& i_key) {
               return i_key.section == "ui.theme" && i_key.key == "theme";
             }});
    return catalog;
  }
};

}  // namespace iv::config
