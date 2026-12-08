#include "Arguments.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <system_error>

#include "iv/base/PathText.h"

namespace iv::cli {
namespace {

constexpr const char* const USAGE =
    "usage: iv_cli [options] <log-file>...\n"
    "       iv_cli devices [--adb PATH]\n"
    "       iv_cli logcat [--adb PATH] [SERIAL]\n"
    "  devices lists the devices, and logcat prints the log of one as it "
    "comes.\n"
    "  The adb server is started if need be, with the adb at --adb PATH or "
    "the\n"
    "  one found.\n"
    "  --rows FIRST COUNT  print rows after the load. FIRST counts from 0, "
    "and\n"
    "                      past the end gives the last page.\n"
    "  --no-cache          read the files as text, without their caches\n"
    "  --search RE         search the rows shown, fields joined by one "
    "space, and\n"
    "                      count the hits"
    " (--search-i ignores case). --rows then\n"
    "                      prints hits.\n"
    "  --positive          start a filter that keeps the lines it matches\n"
    "  --negative          start a filter that removes the lines it matches\n"
    "  --color             start a filter that only marks the lines it "
    "matches\n"
    "  --quick             conditions that narrow what the filters keep\n"
    "  conditions of the filter started last, all of which must match:\n"
    "    --level LETTERS   one of these levels, from VDIWEFS\n"
    "    --pid RE          the process id holds this pattern\n"
    "    --tid RE          the thread id does\n"
    "    --tag RE          the tag does (--tag-i ignores case)\n"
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

    if (name == "--no-cache") {
      options.useCache = false;
      continue;
    }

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

    if (name == "--search" || name == "--search-i") {
      if (left < 1U || options.search) {
        return std::nullopt;
      }
      options.search = logcat::TextMatch{std::string(i_arguments[index]),
                                         name.ends_with("-i")};
      ++index;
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
  for (const char* const file : i_arguments.subspan(index)) {
    options.paths.push_back(base::PathText::fromUtf8(file));
  }
  return options;
}

bool Arguments::isDeviceCommand(std::span<const char* const> i_arguments) {
  if (i_arguments.empty()) {
    return false;
  }
  const std::string_view first = i_arguments.front();
  return first == "devices" || first == "logcat";
}

std::optional<DeviceOptions> Arguments::parseDevice(
    std::span<const char* const> i_arguments) {
  if (!isDeviceCommand(i_arguments)) {
    return std::nullopt;
  }
  DeviceOptions options;
  options.command = std::string_view(i_arguments.front()) == "devices"
                        ? DEVICE_COMMAND_LIST
                        : DEVICE_COMMAND_LOGCAT;
  size_t index = 1U;
  while (index < i_arguments.size()) {
    const std::string_view argument = i_arguments[index++];
    if (argument == "--adb") {
      if (index >= i_arguments.size() || options.adb) {
        return std::nullopt;
      }
      options.adb = base::PathText::fromUtf8(i_arguments[index++]);
    } else if (options.command == DEVICE_COMMAND_LOGCAT && !options.serial &&
               !argument.starts_with("--")) {
      options.serial = std::string(argument);
    } else {
      return std::nullopt;
    }
  }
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
  const bool ignoreCase = name.ends_with("-i");
  const std::string_view field =
      ignoreCase ? name.substr(0U, name.size() - 2U) : name;
  std::optional<logcat::TextMatch>* match = nullptr;
  if (field == "--tag") {
    match = &o_predicate.tag;
  } else if (field == "--message") {
    match = &o_predicate.message;
  } else if (name == "--pid") {  // digits have no case to ignore
    match = &o_predicate.pid;
  } else if (name == "--tid") {
    match = &o_predicate.tid;
  }
  if (match == nullptr || match->has_value()) {
    return false;
  }
  *match = logcat::TextMatch{std::string(value), ignoreCase};
  return true;
}

}  // namespace iv::cli
