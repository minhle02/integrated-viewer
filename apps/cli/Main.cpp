#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <print>
#include <semaphore>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "Provider.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/platform/ThreadPool.h"

namespace iv::cli {
namespace {

// Waits for the load to end, printing what it reports. Returns the exit code.
int32_t report(logcat::Session& i_session, std::counting_semaphore<>& i_wake,
               const std::span<const std::filesystem::path> i_paths) {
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
                     i_paths[*failure->fileIndex].string(),
                     failure->error.message);
      } else if (std::holds_alternative<logcat::LoadFinished>(event)) {
        std::println("files: {}", i_paths.size());
        std::println("lines: {}", lineCount);
        std::println("rows: {}", rowCount);
        return status;
      }
    }
  }
}

int32_t run(const std::vector<std::filesystem::path>& i_paths) {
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
  const auto opened = input->post(logcat::OpenFiles{i_paths});
  if (opened) {
    status = report(*session, wake, i_paths);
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
    if (argc < 2) {
      std::fputs("usage: iv_cli <log-file>...\n", stderr);
      return EXIT_FAILURE;
    }
    return iv::cli::run({argv + 1, argv + argc});
  } catch (const std::exception& error) {
    std::fputs("iv_cli: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_cli: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
