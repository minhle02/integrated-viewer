#include "Report.h"

#include <cstdio>
#include <cstdlib>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <variant>

namespace iv::cli {
namespace {

// In the order of LogLevel.
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

// " [filters 1,3]", or nothing if there are none.
std::string toText(const std::vector<logcat::FilterId>& i_ids) {
  std::string text;
  for (const logcat::FilterId id : i_ids) {
    text += std::format("{}{}", text.empty() ? " [filters " : ",", id);
  }
  if (!text.empty()) {
    text += ']';
  }
  return text;
}

}  // namespace

int32_t Report::follow(logcat::Session& i_session,
                       logcat::InputManager& i_input,
                       std::counting_semaphore<>& i_wake,
                       const Options& i_options) {
  int32_t status = EXIT_SUCCESS;
  uint64_t lineCount = 0U;
  uint64_t rowCount = 0U;
  while (true) {
    i_wake.acquire();
    for (const logcat::Event& event : i_session.drain()) {
      if (const auto* const progress =
              std::get_if<logcat::LoadProgress>(&event)) {
        lineCount = progress->lineCount;
      } else if (const auto* const rows =
                     std::get_if<logcat::RowCountChanged>(&event)) {
        rowCount = rows->rowCount;
      } else if (const auto* const failure =
                     std::get_if<logcat::EngineError>(&event)) {
        status = EXIT_FAILURE;
        if (!failure->fileIndex) {
          std::println(stderr, "iv_cli: {}", failure->error.message);
          return status;  // the load has stopped
        }
        std::println(stderr, "iv_cli: {}: {}",
                     i_options.paths[*failure->fileIndex].string(),
                     failure->error.message);
      } else if (std::holds_alternative<logcat::LoadFinished>(event)) {
        std::println("files: {}", i_options.paths.size());
        std::println("lines: {}", lineCount);
        std::println("rows: {}", rowCount);
        if (!i_options.rows) {
          return status;
        }
        const auto asked = i_input.post(*i_options.rows);
        if (!asked) {
          std::println(stderr, "iv_cli: {}", asked.error().error.message);
          return EXIT_FAILURE;
        }
      } else if (const auto* const ready =
                     std::get_if<logcat::RowsReady>(&event)) {
        print(ready->rows, i_options.paths);
        return status;
      }
    }
  }
}

void Report::print(const std::vector<logcat::Row>& i_rows,
                   const std::span<const std::filesystem::path> i_paths) {
  for (const logcat::Row& row : i_rows) {
    std::println("{}:{}: {} {:>5} {:>5} {} {}: {}{}",
                 i_paths[row.id.segment].string(), row.id.line + 1U, row.time,
                 row.pid, row.tid, LEVEL_LETTERS[row.level], row.tag,
                 row.message, toText(row.matchingFilters));
  }
}

}  // namespace iv::cli
