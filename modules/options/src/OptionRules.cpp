#include "iv/options/OptionRules.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <set>
#include <system_error>
#include <utility>

namespace iv::options {
namespace {

constexpr std::string_view VERSION_KEY = "version";

bool isKeyLetter(const char i_char) {
  return (i_char >= 'a' && i_char <= 'z') || (i_char >= 'A' && i_char <= 'Z') ||
         (i_char >= '0' && i_char <= '9') || i_char == '_' || i_char == '-';
}

bool isNumberKind(const OptionKind i_kind) {
  return i_kind == OPTION_KIND_INTEGER || i_kind == OPTION_KIND_NUMBER;
}

std::string_view trimmed(std::string_view i_text) {
  const size_t first = i_text.find_first_not_of(" \t");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = i_text.find_last_not_of(" \t");
  return i_text.substr(first, last - first + 1U);
}

// The limits as text, as the reason shows them: "1" or "0.5".
std::string limitText(const double i_limit) {
  return std::format("{}", i_limit);
}

// Whether the number is in the range of the spec, or the reason.
std::expected<void, std::string> inRange(const OptionSpec& i_spec,
                                         const double i_number) {
  const bool low = i_spec.min.has_value() && i_number < *i_spec.min;
  const bool high = i_spec.max.has_value() && i_number > *i_spec.max;
  if (!low && !high) {
    return {};
  }
  if (i_spec.min.has_value() && i_spec.max.has_value()) {
    return std::unexpected(std::format("Must be from {} to {}",
                                       limitText(*i_spec.min),
                                       limitText(*i_spec.max)));
  }
  return std::unexpected(
      low ? std::format("Must be at least {}", limitText(*i_spec.min))
          : std::format("Must be at most {}", limitText(*i_spec.max)));
}

std::expected<OptionValue, std::string> checkInteger(
    const OptionSpec& i_spec, const OptionValue& i_value) {
  const int64_t* const integer = std::get_if<int64_t>(&i_value);
  if (integer == nullptr) {
    return std::unexpected("Must be a whole number");
  }
  if (auto range = inRange(i_spec, static_cast<double>(*integer)); !range) {
    return std::unexpected(std::move(range.error()));
  }
  return i_value;
}

std::expected<OptionValue, std::string> checkNumber(
    const OptionSpec& i_spec, const OptionValue& i_value) {
  double number = 0.0;
  if (const double* const real = std::get_if<double>(&i_value)) {
    number = *real;
  } else if (const int64_t* const integer = std::get_if<int64_t>(&i_value)) {
    number = static_cast<double>(*integer);
  } else {
    return std::unexpected("Must be a number");
  }
  if (!std::isfinite(number)) {
    return std::unexpected("Must be a number");
  }
  if (auto range = inRange(i_spec, number); !range) {
    return std::unexpected(std::move(range.error()));
  }
  return OptionValue{number};
}

std::expected<OptionValue, std::string> checkString(
    const OptionValue& i_value) {
  const std::string* const text = std::get_if<std::string>(&i_value);
  if (text == nullptr) {
    return std::unexpected("Must be text");
  }
  if (text->size() > OptionRules::MOST_STRING_BYTES) {
    return std::unexpected(std::format("Must be at most {} bytes",
                                       OptionRules::MOST_STRING_BYTES));
  }
  return i_value;
}

std::expected<OptionValue, std::string> checkChoice(
    const OptionSpec& i_spec, const OptionValue& i_value) {
  const std::string* const text = std::get_if<std::string>(&i_value);
  const bool known =
      text != nullptr &&
      std::ranges::any_of(i_spec.choices, [text](const OptionChoice& i_choice) {
        return i_choice.value == *text;
      });
  if (!known) {
    return std::unexpected("Must be one of the choices");
  }
  return i_value;
}

}  // namespace

bool OptionRules::isKey(const std::string_view i_key) {
  return !i_key.empty() && i_key.size() <= MOST_KEY_BYTES &&
         i_key != VERSION_KEY && std::ranges::all_of(i_key, isKeyLetter);
}

std::expected<void, std::string> OptionRules::checkSpec(
    const OptionSpec& i_spec) {
  if (!isKey(i_spec.key)) {
    return std::unexpected(std::format(
        "the key \"{}\" must be letters, digits, '_' and '-', at most {} "
        "bytes, and not \"version\"",
        i_spec.key, MOST_KEY_BYTES));
  }
  if (i_spec.title.empty()) {
    return std::unexpected("an option needs a title");
  }
  if (i_spec.kind >= OPTION_KIND_MAX) {
    return std::unexpected("an option needs a type");
  }
  const bool hasRange = i_spec.min.has_value() || i_spec.max.has_value();
  if (hasRange && !isNumberKind(i_spec.kind)) {
    return std::unexpected("min and max are only for an integer or a number");
  }
  if (i_spec.min.has_value() && i_spec.max.has_value() &&
      *i_spec.min > *i_spec.max) {
    return std::unexpected("min must not be over max");
  }
  if (i_spec.kind == OPTION_KIND_CHOICE) {
    if (i_spec.choices.empty()) {
      return std::unexpected("a choice needs choices");
    }
    std::set<std::string_view> values;
    for (const OptionChoice& choice : i_spec.choices) {
      if (!values.insert(choice.value).second) {
        return std::unexpected(
            std::format("the choice \"{}\" is there twice", choice.value));
      }
    }
  } else if (!i_spec.choices.empty()) {
    return std::unexpected("choices are only for a choice");
  }
  if (auto fits = check(i_spec, i_spec.fallback); !fits) {
    return std::unexpected(
        std::format("the default does not fit: {}", fits.error()));
  }
  return {};
}

std::expected<OptionValue, std::string> OptionRules::check(
    const OptionSpec& i_spec, const OptionValue& i_value) {
  switch (i_spec.kind) {
    case OPTION_KIND_BOOLEAN:
      if (!std::holds_alternative<bool>(i_value)) {
        return std::unexpected("Must be true or false");
      }
      return i_value;
    case OPTION_KIND_INTEGER:
      return checkInteger(i_spec, i_value);
    case OPTION_KIND_NUMBER:
      return checkNumber(i_spec, i_value);
    case OPTION_KIND_STRING:
      return checkString(i_value);
    case OPTION_KIND_CHOICE:
      return checkChoice(i_spec, i_value);
    case OPTION_KIND_MAX:
      break;
  }
  return std::unexpected("An option of no known type");
}

std::expected<OptionValue, std::string> OptionRules::parse(
    const OptionSpec& i_spec, const std::string_view i_text) {
  switch (i_spec.kind) {
    case OPTION_KIND_BOOLEAN:
      if (i_text == "true" || i_text == "false") {
        return OptionValue{i_text == "true"};
      }
      return std::unexpected("Must be true or false");
    case OPTION_KIND_INTEGER: {
      const std::string_view text = trimmed(i_text);
      int64_t integer = 0;
      const auto [end, error] =
          std::from_chars(text.data(), text.data() + text.size(), integer);
      if (error == std::errc::result_out_of_range) {
        return std::unexpected("Too large");
      }
      if (text.empty() || error != std::errc{} ||
          end != text.data() + text.size()) {
        return std::unexpected("Must be a whole number");
      }
      return check(i_spec, OptionValue{integer});
    }
    case OPTION_KIND_NUMBER: {
      const std::string_view text = trimmed(i_text);
      double number = 0.0;
      const auto [end, error] =
          std::from_chars(text.data(), text.data() + text.size(), number);
      if (text.empty() || error != std::errc{} ||
          end != text.data() + text.size()) {
        return std::unexpected("Must be a number");
      }
      return check(i_spec, OptionValue{number});
    }
    case OPTION_KIND_STRING:
    case OPTION_KIND_CHOICE:
      return check(i_spec, OptionValue{std::string(i_text)});
    case OPTION_KIND_MAX:
      break;
  }
  return std::unexpected("An option of no known type");
}

std::string OptionRules::text(const OptionValue& i_value) {
  return std::visit(
      [](const auto& i_held) -> std::string {
        using Held = std::decay_t<decltype(i_held)>;
        if constexpr (std::is_same_v<Held, bool>) {
          return i_held ? "true" : "false";
        } else if constexpr (std::is_same_v<Held, std::string>) {
          return i_held;
        } else {
          return std::format("{}", i_held);
        }
      },
      i_value);
}

std::string_view OptionRules::label(const OptionSpec& i_spec,
                                    const std::string_view i_value) {
  const auto found =
      std::ranges::find(i_spec.choices, i_value, &OptionChoice::value);
  return found == i_spec.choices.end() ? i_value
                                       : std::string_view(found->label);
}

}  // namespace iv::options
