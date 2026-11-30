#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <print>
#include <semaphore>

#include "Arguments.h"
#include "Provider.h"
#include "Report.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/platform/ThreadPool.h"

namespace iv::cli {
namespace {

// Sends the filters and the files to the engine. False if either is rejected.
bool open(logcat::InputManager& i_input, const Options& i_options) {
  if (i_options.filters) {
    const auto set = i_input.post(logcat::SetFilters{*i_options.filters});
    if (!set) {
      const auto& id = set.error().filterId;
      std::println(stderr, "iv_cli: {}: {}",
                   id ? std::format("filter {}", *id) : "quick filter",
                   set.error().error.message);
      return false;
    }
  }
  const auto opened = i_input.post(logcat::OpenFiles{i_options.paths});
  if (!opened) {
    std::println(stderr, "iv_cli: {}", opened.error().error.message);
  }
  return opened.has_value();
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

  const int32_t status = open(*input, i_options)
                             ? Report::follow(*session, *input, wake, i_options)
                             : EXIT_FAILURE;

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
    const auto options = iv::cli::Arguments::parse({argv + 1, argv + argc});
    if (!options) {
      std::fputs(iv::cli::Arguments::usage(), stderr);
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
