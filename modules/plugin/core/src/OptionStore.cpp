#include "iv/plugin/core/OptionStore.h"

namespace iv::plugin {

std::optional<options::OptionValue> MemoryOptionStore::read(
    const options::OptionId& i_option) const {
  const auto found = m_values.find(i_option);
  if (found == m_values.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::expected<void, std::string> MemoryOptionStore::write(
    const options::OptionId& i_option, const options::OptionValue& i_value) {
  m_values.insert_or_assign(i_option, i_value);
  return {};
}

void MemoryOptionStore::remove(const options::OptionId& i_option) {
  m_values.erase(i_option);
}

}  // namespace iv::plugin
