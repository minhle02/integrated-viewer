#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Value.h"

namespace iv::kvstorage {

// One key of a section, in the order it was read. A key that holds a value that
// a Value cannot give, such as a date or a table, has no value. It has the
// text of the value in TOML, which the codec writes back as it is.
struct Entry {
  std::string key;
  std::optional<Value> value;
  std::string raw;  // not empty if there is no value
};

// The keys and values of one section, and its version.
class Section {
 public:
  // The value of a key, or null if there is none. Also null for a key that
  // holds raw text.
  const Value* find(std::string_view i_key) const;

  // Sets a key, and adds it at the end if it is new. False if the key already
  // had this value.
  bool set(std::string_view i_key, Value i_value);

  // Sets a key to raw TOML text. For the codec.
  void setRaw(std::string_view i_key, std::string i_text);

  // False if there was no such key.
  bool erase(std::string_view i_key);

  // 0 if the text of the section had no version.
  int64_t version() const { return m_version; }
  // False if the version already was this.
  bool setVersion(const int64_t i_version);

  const std::vector<Entry>& entries() const { return m_entries; }

 private:
  Entry* findEntry(std::string_view i_key);

  std::vector<Entry> m_entries;
  int64_t m_version = 0;
};

}  // namespace iv::kvstorage
