#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// Starts programs that run on by themselves, such as a new window of this app.
// It does not wait for them, and they go on after it is gone. The new process
// gets none of this program's files but its standard input, output and error,
// so it holds no lock of this one. Not for the web.
class ProcessStarter {
 public:
  ProcessStarter() = default;
  ProcessStarter(const ProcessStarter&) = delete;
  ProcessStarter& operator=(const ProcessStarter&) = delete;
  ~ProcessStarter();

  // Starts i_program with i_arguments, which do not include its own name.
  // Main thread only.
  std::expected<void, base::Error> start(
      const std::filesystem::path& i_program,
      const std::vector<std::string>& i_arguments);

 private:
  // On POSIX: the children started, which are reaped once they end, so that
  // none is left as a zombie for long.
  std::vector<int64_t> m_children;
};

}  // namespace iv::platform
