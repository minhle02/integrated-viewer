#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace iv::engine {

// What the command line asks for.
struct HostOptions {
  std::optional<std::filesystem::path> cacheFolder;  // for the host's files
  uint32_t threads = 4U;
  std::optional<std::chrono::milliseconds> openTimeout;
  uint8_t logLevel = 3U;   // an IV_LOG_LEVEL_* of iv/base/Log.h: warning
  bool openPaths = false;  // a viewer may name files of this machine
  bool streams =
      false;  // a viewer may stream the logs of this machine's devices
  std::optional<std::filesystem::path>
      captureFolder;  // where streams are written
  bool help = false;
};

// Reads the command line.
class HostArguments {
 public:
  static const char* usage();

  // The words after the program's name, or why they are not right. Each option
  // takes its value as the next word, and may be given once.
  static std::expected<HostOptions, std::string> parse(
      std::span<const std::string> i_words);
};

}  // namespace iv::engine
