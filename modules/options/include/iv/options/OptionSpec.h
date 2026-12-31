#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace iv::options {

// The kind of value that an option holds.
enum OptionKind : uint8_t {
  OPTION_KIND_BOOLEAN = 0,
  OPTION_KIND_INTEGER,
  OPTION_KIND_NUMBER,
  OPTION_KIND_STRING,
  OPTION_KIND_CHOICE,  // a string, one of the values of the choices
  OPTION_KIND_MAX,
};

// The value of an option. The same types as kvstorage::Scalar, in the same
// order, so a value goes to the store as it is.
using OptionValue = std::variant<bool, int64_t, double, std::string>;

// One choice of a choice option: the value that is kept, and what the
// drop-down shows.
struct OptionChoice {
  std::string value;
  std::string label;

  bool operator==(const OptionChoice&) const = default;
};

// What an option is: how the settings page shows it, and what values fit.
struct OptionSpec {
  std::string key;          // unique in its part
  std::string title;        // the name that the page shows
  std::string description;  // may be empty
  OptionKind kind = OPTION_KIND_BOOLEAN;
  OptionValue fallback = false;  // the default
  // Integer and number only. None: no limit at that end.
  std::optional<double> min;
  std::optional<double> max;
  std::vector<OptionChoice> choices;  // choice only, in the drop-down's order
  // An export of the configuration leaves it out.
  bool secret = false;

  bool operator==(const OptionSpec&) const = default;
};

}  // namespace iv::options
