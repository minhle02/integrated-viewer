#include "Arguments.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <system_error>

namespace iv::cli {
namespace {

constexpr const char* const USAGE =
    "usage: iv_cli [options] <log-file>...\n"
    "  --rows FIRST COUNT  print rows after the load. FIRST counts from 0, "
    "and\n"
    "                      past the end gives the last page.\n"
    "  --positive          start a filter that keeps the lines it matches\n"
    "  --negative          start a filter that removes the lines it matches\n"
    "  --color             start a filter that only marks the lines it "
    "matches\n"
    "  --quick             conditions that narrow what the filters keep\n"
    "  conditions of the filter started last, all of which must match:\n"
    "    --level LETTERS   one of these levels, from VDIWEFS\n"
    "    --pid N,N         one of these process ids\n"
    "    --tid N,N         one of these thread ids\n"
    "    --tag RE          the tag holds this pattern (--tag-i ignores case)\n"
    "    --message RE      the message does (--message-i ignores case)\n";

// In the order of LogLevel, after LOG_LEVEL_UNKNOWN.
constexpr std::string_view LEVEL_LETTERS = "VDIWEFS";

// All of i_text as a number, or nothing.
template <class Number>
std::optional<Number> toNumber(const std::string_view i_text) {
  Number value = 0U;
  // A string_view is not null-terminated: from_chars needs both ends.
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  const auto [stop, error] = std::from_chars(begin, end, value);
  if (error != std::errc{} || stop != end) {
    return std::nullopt;
  }
  return value;
}

// Numbers separated by commas, or nothing.
std::optional<std::vector<uint32_t>> toNumbers(std::string_view i_text) {
  std::vector<uint32_t> numbers;
  while (true) {
    const size_t comma = i_text.find(',');
    const auto number = toNumber<uint32_t>(i_text.substr(0U, comma));
    if (!number) {
      return std::nullopt;
    }
    numbers.push_back(*number);
    if (comma == std::string_view::npos) {
      return numbers;
    }
    i_text.remove_prefix(comma + 1U);
  }
}

// The kind of filter that an option starts, if it starts one.
std::optional<logcat::FilterKind> toKind(const std::string_view i_option) {
  if (i_option == "--positive") {
    return logcat::FILTER_KIND_POSITIVE;
  }
  if (i_option == "--negative") {
    return logcat::FILTER_KIND_NEGATIVE;
  }
  if (i_option == "--color") {
    return logcat::FILTER_KIND_COLOR;
  }
  return std::nullopt;
}

std::optional<logcat::LevelMask> toLevels(const std::string_view i_letters) {
  uint32_t levels = 0U;
  for (const char letter : i_letters) {
    const size_t index = LEVEL_LETTERS.find(letter);
    if (index == std::string_view::npos) {
      return std::nullopt;
    }
    levels |= 1U << (index + 1U);
  }
  if (levels == 0U) {
    return std::nullopt;
  }
  return static_cast<logcat::LevelMask>(levels);
}

}  // namespace

const char* Arguments::usage() { return USAGE; }

std::optional<Options> Arguments::parse(
    std::span<const char* const> i_arguments) {
  Options options;
  // The filter that the next condition belongs to.
  logcat::Predicate* current = nullptr;
  size_t index = 0U;
  while (index < i_arguments.size() &&
         std::string_view(i_arguments[index]).starts_with("--")) {
    const std::string_view name = i_arguments[index++];
    const size_t left = i_arguments.size() - index;

    if (name == "--rows") {
      if (left < 2U) {
        return std::nullopt;
      }
      const auto first = toNumber<uint64_t>(i_arguments[index]);
      const auto count = toNumber<uint32_t>(i_arguments[index + 1U]);
      if (!first || !count) {
        return std::nullopt;
      }
      options.rows = logcat::FetchRows{*first, *count};
      index += 2U;
      continue;
    }

    if (name == "--quick") {
      if (!options.filters) {
        options.filters.emplace();
      }
      current = &options.filters->quick;
      continue;
    }
    if (const auto kind = toKind(name)) {
      if (!options.filters) {
        options.filters.emplace();
      }
      auto& filters = options.filters->filters;
      filters.push_back(logcat::Filter{
          static_cast<logcat::FilterId>(filters.size() + 1U), *kind, true, {}});
      current = &filters.back().when;
      continue;
    }

    if (current == nullptr || left < 1U ||
        !addCondition(*current, {name, i_arguments[index]})) {
      return std::nullopt;
    }
    ++index;
  }

  if (index >= i_arguments.size()) {
    return std::nullopt;  // no files
  }
  const auto files = i_arguments.subspan(index);
  options.paths.assign(files.begin(), files.end());
  return options;
}

bool Arguments::addCondition(logcat::Predicate& o_predicate,
                             const ConditionOption& i_option) {
  const std::string_view name = i_option.name;
  const std::string_view value = i_option.value;
  if (name == "--level") {
    const auto levels = toLevels(value);
    if (!levels || o_predicate.levels != 0U) {
      return false;
    }
    o_predicate.levels = *levels;
    return true;
  }
  if (name == "--pid" || name == "--tid") {
    auto& list = name == "--pid" ? o_predicate.pids : o_predicate.tids;
    auto numbers = toNumbers(value);
    if (!numbers || !list.empty()) {
      return false;
    }
    list = std::move(*numbers);
    return true;
  }

  const bool ignoreCase = name.ends_with("-i");
  const std::string_view field =
      ignoreCase ? name.substr(0U, name.size() - 2U) : name;
  if (field != "--tag" && field != "--message") {
    return false;
  }
  auto& match = field == "--tag" ? o_predicate.tag : o_predicate.message;
  if (match) {
    return false;
  }
  match = logcat::TextMatch{std::string(value), ignoreCase};
  return true;
}

}  // namespace iv::cli
