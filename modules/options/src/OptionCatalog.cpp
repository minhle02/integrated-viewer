#include "iv/options/OptionCatalog.h"

#include <algorithm>
#include <utility>

#include "iv/options/OptionRules.h"

namespace iv::options {

void OptionCatalog::setParts(std::vector<OptionPart> i_parts) {
  m_parts = std::move(i_parts);
}

const OptionEntry* OptionCatalog::find(const OptionId& i_option) const {
  const auto part = std::ranges::find(m_parts, i_option.part, &OptionPart::id);
  if (part == m_parts.end()) {
    return nullptr;
  }
  const auto entry = std::ranges::find_if(
      part->entries, [&i_option](const OptionEntry& i_entry) {
        return i_entry.spec.key == i_option.key;
      });
  return entry == part->entries.end() ? nullptr : &*entry;
}

std::expected<void, std::string> OptionCatalog::write(
    const OptionId& i_option, const OptionValue& i_value) const {
  const OptionEntry* const entry = find(i_option);
  if (entry == nullptr) {
    return std::unexpected("No such option");
  }
  auto value = OptionRules::check(entry->spec, i_value);
  if (!value) {
    return std::unexpected(std::move(value.error()));
  }
  return entry->write(*value);
}

void OptionCatalog::reset(const OptionId& i_option) const {
  if (const OptionEntry* const entry = find(i_option)) {
    entry->reset();
  }
}

bool OptionCatalog::changed(const OptionEntry& i_entry) {
  return i_entry.read() != i_entry.spec.fallback;
}

}  // namespace iv::options
