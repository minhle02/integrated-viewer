#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <print>

#include "Provider.h"

namespace iv::cli {
namespace {

int32_t run(const char* const i_logPath) {
  const auto files = Provider<ports::FileSystem>::create();
  const auto executor = Provider<ports::Executor>::create();
  const auto engine =
      Provider<logcat::Engine>::create(logcat::Ports{*files, *executor});

  const auto summary = engine->summarize(i_logPath);
  if (!summary) {
    std::println(stderr, "iv_cli: {}", summary.error().message);
    return EXIT_FAILURE;
  }

  std::println("bytes: {}", summary->byteCount);
  std::println("lines: {}", summary->lineCount);
  return EXIT_SUCCESS;
}

}  // namespace
}  // namespace iv::cli

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    if (argc != 2) {
      std::fputs("usage: iv_cli <log-file>\n", stderr);
      return EXIT_FAILURE;
    }
    return iv::cli::run(argv[1]);
  } catch (const std::exception& error) {
    std::fputs("iv_cli: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_cli: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
