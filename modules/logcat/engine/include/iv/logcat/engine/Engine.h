#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Ports.h"

namespace iv::logcat {

struct FileSummary {
  uint64_t byteCount = 0U;
  uint64_t lineCount = 0U;
};

class Engine {
 public:
  explicit Engine(const Ports i_ports);

  // Skeleton only: a blocking call that proves the layers are wired together.
  // Milestone M1 replaces it with the command and event API.
  std::expected<FileSummary, base::Error> summarize(
      const std::filesystem::path& i_path) const;

 private:
  Ports m_ports;
};

}  // namespace iv::logcat
