#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <print>
#include <semaphore>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "Provider.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/platform/ThreadPool.h"

namespace iv::cli {
namespace {

constexpr const char* const USAGE =
    "usage: iv_cli [--rows FIRST COUNT] <log-file>...\n"
    "  FIRST counts rows from 0, and past the end gives the last page.\n";

// In the order of LogLevel.
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

struct Options {
  std::optional<logcat::FetchRows> fetch;  // rows to print after the load
  std::vector<std::filesystem::path> paths;
};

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

// The arguments after the program's name, or nothing if they are not right.
std::optional<Options> parse(std::span<const char* const> i_arguments) {
  Options options;
  if (!i_arguments.empty() && std::string_view(i_arguments[0]) == "--rows") {
    if (i_arguments.size() < 3U) {
      return std::nullopt;
    }
    const auto first = toNumber<uint64_t>(i_arguments[1]);
    const auto count = toNumber<uint32_t>(i_arguments[2]);
    if (!first || !count) {
      return std::nullopt;
    }
    options.fetch = logcat::FetchRows{*first, *count};
    i_arguments = i_arguments.subspan(3U);
  }
  if (i_arguments.empty()) {
    return std::nullopt;
  }
  options.paths.assign(i_arguments.begin(), i_arguments.end());
  return options;
}

// One line each, starting with the file and line it is on, counting from 1.
void print(const std::vector<logcat::Row>& i_rows,
           const std::span<const std::filesystem::path> i_paths) {
  for (const logcat::Row& row : i_rows) {
    std::println("{}:{}: {} {:5} {:5} {} {}: {}",
                 i_paths[row.id.segment].string(), row.id.line + 1U, row.time,
                 row.pid, row.tid, LEVEL_LETTERS[row.level], row.tag,
                 row.message);
  }
}

// Waits for the load to end and for the rows asked for, printing what arrives.
// Returns the exit code.
int32_t report(logcat::Session& i_session, logcat::InputManager& i_input,
               std::counting_semaphore<>& i_wake, const Options& i_options) {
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
        if (!i_options.fetch) {
          return status;
        }
        const auto asked = i_input.post(*i_options.fetch);
        if (!asked) {
          std::println(stderr, "iv_cli: {}", asked.error().message);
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

int32_t run(const Options& i_options) {
  // Declared in the order they depend on each other, so that they are destroyed
  // safely also if something throws.
  const auto files = Provider<ports::FileSystem>::create();
  const auto pool = Provider<platform::ThreadPool>::create();
  const auto looper = std::make_shared<logcat::Looper>();
  std::counting_semaphore<> wake(0);
  const auto session = Provider<logcat::Session>::create(
      logcat::Ports{*files, *pool}, looper, [&wake] { wake.release(); });
  const auto input = Provider<logcat::InputManager>::create(*looper);
  logcat::LooperThread thread(*looper, *session);
  thread.start();

  int32_t status = EXIT_FAILURE;
  const auto opened = input->post(logcat::OpenFiles{i_options.paths});
  if (opened) {
    status = report(*session, *input, wake, i_options);
  } else {
    std::println(stderr, "iv_cli: {}", opened.error().message);
  }

  thread.shutdown();
  pool->shutdown();
  return status;
}

}  // namespace
}  // namespace iv::cli

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    const auto options = iv::cli::parse({argv + 1, argv + argc});
    if (!options) {
      std::fputs(iv::cli::USAGE, stderr);
      return EXIT_FAILURE;
    }
    return iv::cli::run(*options);
  } catch (const std::exception& error) {
    std::fputs("iv_cli: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_cli: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
