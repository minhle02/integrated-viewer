// The program that holds one engine for a host: see
// docs/upgrade/06_modularity/06_host_program/DESIGN.md.
#include <cstdio>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "HostArguments.h"
#include "iv/host/HostProgram.h"
#include "iv/host/RootedCacheStore.h"
#include "iv/host/VolumeCacheStore.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/StdioPipes.h"

namespace iv::engine {
namespace {

constexpr int EXIT_BAD_ARGUMENTS = 2;

int serve(const HostOptions& i_options) {
  // First, before anything else uses stdin and stdout.
  auto pipes = platform::StdioPipes::takeOver();
  if (!pipes) {
    std::fprintf(stderr, "iv_engine: %s\n", pipes.error().message.c_str());
    return 1;
  }

  // The caches of a file of this machine are beside it; those of the host's
  // files are under a folder, by their names, if there is one.
  platform::DiskCacheStore disk;
  std::optional<host::RootedCacheStore> rooted;
  if (i_options.cacheFolder) {
    rooted.emplace(disk, *i_options.cacheFolder);
  }
  host::VolumeCacheStore caches({.files = i_options.openPaths ? &disk : nullptr,
                                 .host = rooted ? &*rooted : nullptr});
  platform::StdFileSystem files;

  const host::HostSettings settings{.threads = i_options.threads,
                                    .openTimeout = i_options.openTimeout,
                                    .logLevel = i_options.logLevel};
  host::HostProgram program(
      **pipes, **pipes,
      {.caches = &caches, .disk = i_options.openPaths ? &files : nullptr},
      settings);
  return program.run();
}

}  // namespace
}  // namespace iv::engine

int main(const int i_argc, const char* const* const i_argv) {
  try {
    const std::vector<std::string> words = iv::platform::CommandLine::arguments(
        std::span<const char* const>(i_argv, static_cast<size_t>(i_argc)));
    const auto options = iv::engine::HostArguments::parse(words);
    if (!options) {
      std::fprintf(stderr, "iv_engine: %s\n%s", options.error().c_str(),
                   iv::engine::HostArguments::usage());
      return iv::engine::EXIT_BAD_ARGUMENTS;
    }
    if (options->help) {
      std::fputs(iv::engine::HostArguments::usage(), stdout);
      return 0;
    }
    return iv::engine::serve(*options);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "iv_engine: %s\n", error.what());
    return 1;
  }
}
