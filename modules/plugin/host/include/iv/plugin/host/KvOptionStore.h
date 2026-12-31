#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/OptionStore.h"

namespace iv::plugin {

// The values of the plugins in the settings: a section <prefix><name> for each
// plugin. With the prefix of the options, it has a key for each option that is
// not at its default. With the prefix of the storage, it has what the plugin
// keeps for itself. It is the only part of the app that knows the names of
// these sections.
class KvOptionStore : public OptionStore {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION_PREFIX = "plugins.options.";
  static constexpr std::string_view STORAGE_PREFIX = "plugins.storage.";

  // The store must outlive this object, and the characters of the prefix too.
  explicit KvOptionStore(kvstorage::Store& o_store,
                         const std::string_view i_prefix = SECTION_PREFIX)
      : m_store(&o_store), m_prefix(i_prefix) {}

  // A value that is not a scalar, such as a list, is none.
  std::optional<options::OptionValue> read(
      const options::OptionId& i_option) const override;
  std::expected<void, std::string> write(
      const options::OptionId& i_option,
      const options::OptionValue& i_value) override;
  void remove(const options::OptionId& i_option) override;

  // The section of a plugin's options.
  static std::string sectionOf(std::string_view i_plugin);

 private:
  kvstorage::SettingKey keyOf(const options::OptionId& i_option) const;

  kvstorage::Store* m_store;
  std::string_view m_prefix;
};

}  // namespace iv::plugin
