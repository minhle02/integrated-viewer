#include "HostArguments.h"

#include <array>
#include <charconv>
#include <set>
#include <string_view>
#include <system_error>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"

namespace iv::engine {
namespace {

struct LevelName {
  std::string_view name;
  uint8_t level;
};

constexpr std::array<LevelName, 6> LEVELS{{{"fatal", IV_LOG_LEVEL_FATAL},
                                           {"error", IV_LOG_LEVEL_ERROR},
                                           {"warning", IV_LOG_LEVEL_WARNING},
                                           {"info", IV_LOG_LEVEL_INFO},
                                           {"debug", IV_LOG_LEVEL_DEBUG},
                                           {"verbose", IV_LOG_LEVEL_VERBOSE}}};

constexpr uint32_t MOST_THREADS = 256U;

// A whole number of 1 to i_most, written in digits only.
std::optional<uint32_t> number(const std::string_view i_text,
                               const uint32_t i_most) {
  uint32_t value = 0U;
  const std::string text(i_text);
  const char* const end = text.c_str() + text.size();
  const auto parsed = std::from_chars(text.c_str(), end, value);
  if (parsed.ec != std::errc{} || parsed.ptr != end || value < 1U ||
      value > i_most) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

const char* HostArguments::usage() {
  return "usage: iv_logcat_host [options]\n"
         "  Holds one engine for a host, which talks to it over stdin and "
         "stdout.\n"
         "options:\n"
         "  --cache-folder <path>    where the caches of the host's files are "
         "kept (none: they are read as text)\n"
         "  --threads <n>            threads that read and parse, 1 to 256 "
         "(default 4)\n"
         "  --open-timeout <s>       seconds an open waits for a file that is "
         "not complete (default: for ever)\n"
         "  --log-level <name>       fatal, error, warning, info, debug or "
         "verbose (default warning)\n"
         "  --open-paths             a viewer may name files of this machine\n"
         "  --streams                a viewer may stream the logs of the "
         "devices of this machine (needs --capture-folder)\n"
         "  --capture-folder <path>  where the logs of streams are written\n"
         "  --help                   this text\n";
}

std::expected<HostOptions, std::string> HostArguments::parse(
    const std::span<const std::string> i_words) {
  HostOptions options;
  std::set<std::string_view> given;
  for (size_t index = 0U; index < i_words.size(); ++index) {
    const std::string_view word = i_words[index];
    if (!given.insert(word).second) {
      return std::unexpected(std::string(word) + " is given twice");
    }
    if (word == "--help") {
      options.help = true;
      continue;
    }
    if (word == "--open-paths") {
      options.openPaths = true;
      continue;
    }
    if (word == "--streams") {
      options.streams = true;
      continue;
    }
    if (word != "--cache-folder" && word != "--capture-folder" &&
        word != "--threads" && word != "--open-timeout" &&
        word != "--log-level") {
      return std::unexpected("unknown option " + std::string(word));
    }
    if (index + 1U >= i_words.size()) {
      return std::unexpected(std::string(word) + " needs a value");
    }
    const std::string_view value = i_words[++index];
    if (word == "--cache-folder") {
      if (value.empty()) {
        return std::unexpected("--cache-folder needs a path");
      }
      options.cacheFolder = base::PathText::fromUtf8(value);
    } else if (word == "--capture-folder") {
      if (value.empty()) {
        return std::unexpected("--capture-folder needs a path");
      }
      options.captureFolder = base::PathText::fromUtf8(value);
    } else if (word == "--threads") {
      const auto threads = number(value, MOST_THREADS);
      if (!threads) {
        return std::unexpected("--threads is a number from 1 to 256");
      }
      options.threads = *threads;
    } else if (word == "--open-timeout") {
      const auto seconds = number(value, 7U * 24U * 3600U);
      if (!seconds) {
        return std::unexpected(
            "--open-timeout is a number of seconds, 1 or more");
      }
      options.openTimeout = std::chrono::seconds(*seconds);
    } else {
      bool known = false;
      for (const LevelName& level : LEVELS) {
        if (level.name == value) {
          options.logLevel = level.level;
          known = true;
        }
      }
      if (!known) {
        return std::unexpected(
            "--log-level is fatal, error, warning, info, "
            "debug or verbose");
      }
    }
  }
  if (!options.help && options.streams != options.captureFolder.has_value()) {
    return std::unexpected(options.streams
                               ? "--streams needs --capture-folder"
                               : "--capture-folder is for --streams");
  }
  return options;
}

}  // namespace iv::engine
