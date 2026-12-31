#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/kvstorage/Section.h"
#include "iv/kvstorage/Value.h"

namespace iv::kvstorage {

// One thing of a list, such as a filter set: its own fields, and its rows, such
// as its filters.
struct Item {
  Record fields;
  std::string rowsKey;  // empty if there are no rows
  Records rows;

  bool operator==(const Item&) const = default;
};

struct ItemList {
  std::string id;
  int64_t version = 0;  // 0 if the text gives none
  std::vector<Item> items;

  bool operator==(const ItemList&) const = default;
};

// Keys and values of one section of the store. The version of the values is 0
// if the text gives none.
struct SettingsTable {
  std::string section;
  Section values;
};

// The content of a configuration file.
struct Document {
  int64_t format = 1;
  std::vector<ItemList> lists;
  std::vector<SettingsTable> settings;
};

// Changes a configuration file to a Document and back. It knows no part: it
// reads any list and any table of settings.
class DocumentCodec {
 public:
  // The newest format that this build reads.
  static constexpr int64_t FORMAT = 1;
  // The most bytes of a text that is read.
  static constexpr size_t MOST_BYTES = size_t{1024} * 1024U;

  // An error if the text is not TOML, and it says the line. Also an error for a
  // text with no format, with a newer format, or larger than MOST_BYTES. A
  // value that no Document can hold is left out.
  static std::expected<Document, base::Error> parse(std::string_view i_text);

  // The format, the empty lists, the versions, the items and the tables of
  // settings, in this order.
  static std::string print(const Document& i_document);
};

}  // namespace iv::kvstorage
