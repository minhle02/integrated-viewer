#include "iv/kvstorage/Section.h"

#include <algorithm>
#include <utility>

namespace iv::kvstorage {

const Value* Section::find(const std::string_view i_key) const {
  const auto found = std::ranges::find_if(
      m_entries,
      [i_key](const Entry& i_entry) { return i_entry.key == i_key; });
  if (found == m_entries.end()) {
    return nullptr;
  }
  return found->value ? &*found->value : nullptr;
}

Entry* Section::findEntry(const std::string_view i_key) {
  const auto found = std::ranges::find_if(
      m_entries,
      [i_key](const Entry& i_entry) { return i_entry.key == i_key; });
  return found == m_entries.end() ? nullptr : &*found;
}

bool Section::set(const std::string_view i_key, Value i_value) {
  Entry* const entry = findEntry(i_key);
  if (entry == nullptr) {
    m_entries.push_back({std::string(i_key), std::move(i_value), {}});
    return true;
  }
  if (entry->value.has_value() && *entry->value == i_value) {
    return false;
  }
  entry->value = std::move(i_value);
  entry->raw.clear();
  return true;
}

void Section::setRaw(const std::string_view i_key, std::string i_text) {
  Entry* const entry = findEntry(i_key);
  if (entry == nullptr) {
    m_entries.push_back({std::string(i_key), std::nullopt, std::move(i_text)});
    return;
  }
  entry->value.reset();
  entry->raw = std::move(i_text);
}

bool Section::erase(const std::string_view i_key) {
  return std::erase_if(m_entries, [i_key](const Entry& i_entry) {
           return i_entry.key == i_key;
         }) > 0U;
}

bool Section::setVersion(const int64_t i_version) {
  if (m_version == i_version) {
    return false;
  }
  m_version = i_version;
  return true;
}

}  // namespace iv::kvstorage
