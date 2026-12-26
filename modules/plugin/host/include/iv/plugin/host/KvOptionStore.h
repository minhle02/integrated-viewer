#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/OptionStore.h"

namespace iv::plugin {

// The values of the options of the plugins, in the settings: the section
// plugins.options.<name> for each plugin, with a key for each option that is
// not at its default. It is the only part of the app that knows the names of
// these sections.
class KvOptionStore : public OptionStore {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION_PREFIX = "plugins.options.";

  // The store must outlive this object.
  explicit KvOptionStore(kvstorage::Store& o_store) : m_store(&o_store) {}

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
  kvstorage::Store* m_store;
};

}  // namespace iv::plugin
