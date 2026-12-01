#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <semaphore>
#include <span>
#include <vector>

#include "Arguments.h"
#include "iv/base/Error.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Row.h"
#include "iv/logcat/engine/Session.h"

namespace iv::cli {

// Prints what the engine reports.
class Report {
 public:
  // Waits for the load to end, then for the search and the rows asked for,
  // printing what arrives. i_wake is released when events are waiting. Returns
  // the exit code.
  static int32_t follow(logcat::Session& i_session,
                        logcat::InputManager& i_input,
                        std::counting_semaphore<>& i_wake,
                        const Options& i_options);

 private:
  // Posts a request. False, after saying why, if it is rejected.
  static bool send(logcat::InputManager& i_input, logcat::Request i_request);

  // Says what went wrong, with the file if one is to blame.
  static void printError(const std::optional<uint32_t> i_fileIndex,
                         const base::Error& i_error,
                         const std::span<const std::filesystem::path> i_paths);

  // One line each: the file and line it is on, counting from 1, the line as
  // written, and the filters that match it, if any.
  static void print(const std::vector<logcat::Row>& i_rows,
                    const std::span<const std::filesystem::path> i_paths);
};

}  // namespace iv::cli
