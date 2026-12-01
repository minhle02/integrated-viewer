#pragma once

#include <cstdint>
#include <filesystem>
#include <semaphore>
#include <span>
#include <vector>

#include "Arguments.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Row.h"
#include "iv/logcat/engine/Session.h"

namespace iv::cli {

// Prints what the engine reports.
class Report {
 public:
  // Waits for the load to end, and for the rows asked for, printing what
  // arrives. i_wake is released when events are waiting. Returns the exit code.
  static int32_t follow(logcat::Session& i_session,
                        logcat::InputManager& i_input,
                        std::counting_semaphore<>& i_wake,
                        const Options& i_options);

 private:
  // One line each, starting with the file and line it is on, counting from 1,
  // and ending with the filters that match, if any.
  static void print(const std::vector<logcat::Row>& i_rows,
                    const std::span<const std::filesystem::path> i_paths);
};

}  // namespace iv::cli
