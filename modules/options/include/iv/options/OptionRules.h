#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include "iv/options/OptionSpec.h"

namespace iv::options {

// The rules of options: which keys and specs are good, and which values fit a
// spec.
class OptionRules {
 public:
  // The longest key and the longest string value, in bytes.
  static constexpr size_t MOST_KEY_BYTES = 64U;
  static constexpr size_t MOST_STRING_BYTES = 1024U;

  // Letters, digits, '_' and '-', at most MOST_KEY_BYTES. Not "version": the
  // store keeps the version of a section in that key.
  static bool isKey(std::string_view i_key);

  // Whether the spec is good, or the reason: a key that is not good, no
  // title, a default that does not fit, a min or max on a kind that is not a
  // number, a min over the max, choices on a kind that is not a choice, a
  // choice with no choices, or a choice value twice.
  static std::expected<void, std::string> checkSpec(const OptionSpec& i_spec);

  // The value in the kind of the spec, or the reason that it does not fit. An
  // integer for a number becomes a double. A number that is NaN or infinite
  // does not fit, nor a string over MOST_STRING_BYTES.
  static std::expected<OptionValue, std::string> check(
      const OptionSpec& i_spec, const OptionValue& i_value);

  // The text of a field as a value of the spec, or the reason that it does not
  // fit. A boolean takes "true" and "false"; a choice takes one of its values.
  // Spaces at the ends of the text of a number are ignored.
  static std::expected<OptionValue, std::string> parse(const OptionSpec& i_spec,
                                                       std::string_view i_text);

  // The value as a field shows it, and as parse() takes it back.
  static std::string text(const OptionValue& i_value);

  // What a choice option shows for a value: its label, or the value itself if
  // no choice has it.
  static std::string_view label(const OptionSpec& i_spec,
                                std::string_view i_value);
};

}  // namespace iv::options
