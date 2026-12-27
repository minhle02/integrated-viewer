#pragma once

#include <compare>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "iv/options/OptionSpec.h"

namespace iv::options {

// One option on the settings page, and how to reach its value. The functions
// belong to the part's owner, such as the app for Appearance or a plugin.
struct OptionEntry {
  OptionSpec spec;
  // The value now, in the kind of the spec.
  std::function<OptionValue()> read;
  // Keeps a value that fits the spec. The reason if it could not keep it.
  std::function<std::expected<void, std::string>(const OptionValue&)> write;
  // Back to the default.
  std::function<void()> reset;
};

// One part of the settings page: Appearance, or one plugin.
struct OptionPart {
  std::string id;     // "appearance", or the plugin's name
  std::string title;  // "Appearance", or the plugin's title
  std::vector<OptionEntry> entries;
};

// Which option: the id of its part and its key.
struct OptionId {
  std::string part;
  std::string key;

  auto operator<=>(const OptionId&) const = default;
};

// The parts of the settings page, in the order that the page shows them.
class OptionCatalog {
 public:
  std::span<const OptionPart> parts() const { return m_parts; }
  void setParts(std::vector<OptionPart> i_parts);

  // The entry of the option, or null.
  const OptionEntry* find(const OptionId& i_option) const;

  // Checks the value against the spec, then keeps it. The reason if there is
  // no such option, if the value does not fit, or if the entry could not keep
  // it.
  std::expected<void, std::string> write(const OptionId& i_option,
                                         const OptionValue& i_value) const;

  // The option goes back to its default. Nothing if there is no such option.
  void reset(const OptionId& i_option) const;

  // Whether the entry's value is not its default.
  static bool changed(const OptionEntry& i_entry);

 private:
  std::vector<OptionPart> m_parts;
};

}  // namespace iv::options
