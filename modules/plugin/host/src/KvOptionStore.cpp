#include "iv/plugin/host/KvOptionStore.h"

#include <format>
#include <type_traits>
#include <variant>

#include "iv/base/Log.h"

namespace iv::plugin {

kvstorage::SettingKey KvOptionStore::keyOf(
    const options::OptionId& i_option) const {
  return {.section = std::format("{}{}", m_prefix, i_option.part),
          .key = i_option.key};
}

std::string KvOptionStore::sectionOf(const std::string_view i_plugin) {
  return std::format("{}{}", SECTION_PREFIX, i_plugin);
}

std::optional<options::OptionValue> KvOptionStore::read(
    const options::OptionId& i_option) const {
  const std::optional<kvstorage::Value> value = m_store->get(keyOf(i_option));
  if (!value) {
    return std::nullopt;
  }
  return std::visit(
      [](const auto& i_held) -> std::optional<options::OptionValue> {
        using Held = std::decay_t<decltype(i_held)>;
        if constexpr (std::is_constructible_v<options::OptionValue, Held>) {
          return options::OptionValue{i_held};
        } else {
          return std::nullopt;
        }
      },
      *value);
}

std::expected<void, std::string> KvOptionStore::write(
    const options::OptionId& i_option, const options::OptionValue& i_value) {
  const kvstorage::SettingKey key = keyOf(i_option);
  m_store->setVersion(key.section, VERSION);
  auto stored = m_store->set(
      key,
      std::visit([](const auto& i_held) { return kvstorage::Value{i_held}; },
                 i_value));
  if (!stored) {
    IV_LOG_WARNING("the value {} of plugin {} is not kept: {}", i_option.key,
                   i_option.part, stored.error().message);
    return std::unexpected(stored.error().message);
  }
  return {};
}

void KvOptionStore::remove(const options::OptionId& i_option) {
  m_store->remove(keyOf(i_option));
}

}  // namespace iv::plugin
