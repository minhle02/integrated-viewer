#pragma once

#include <expected>
#include <map>
#include <optional>
#include <string>

#include "iv/options/OptionCatalog.h"
#include "iv/options/OptionSpec.h"

namespace iv::plugin {

// Where the values of the options of the plugins are kept. In an OptionId, the
// part is the plugin's name. The store keeps a value as it is given: the
// plugin checks it against the spec. Used on the UI thread only.
class OptionStore {
 public:
  OptionStore() = default;
  OptionStore(const OptionStore&) = delete;
  OptionStore& operator=(const OptionStore&) = delete;
  virtual ~OptionStore() = default;

  // The kept value, or none.
  virtual std::optional<options::OptionValue> read(
      const options::OptionId& i_option) const = 0;
  // The reason if it could not keep it.
  virtual std::expected<void, std::string> write(
      const options::OptionId& i_option,
      const options::OptionValue& i_value) = 0;
  virtual void remove(const options::OptionId& i_option) = 0;
};

// Keeps the values in memory only: for a host with no settings, and for tests.
class MemoryOptionStore : public OptionStore {
 public:
  std::optional<options::OptionValue> read(
      const options::OptionId& i_option) const override;
  std::expected<void, std::string> write(
      const options::OptionId& i_option,
      const options::OptionValue& i_value) override;
  void remove(const options::OptionId& i_option) override;

 private:
  std::map<options::OptionId, options::OptionValue> m_values;
};

}  // namespace iv::plugin
