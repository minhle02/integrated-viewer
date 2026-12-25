// The program that holds one engine for a host: see
// docs/features/remote-engine/DESIGN.md.
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "HostArguments.h"
#include "iv/base/Log.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/host/HostProgram.h"
#include "iv/host/RootedCacheStore.h"
#include "iv/host/VolumeCacheStore.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/SocketTransport.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/StdioPipes.h"

namespace iv::engine {
namespace {

constexpr int EXIT_BAD_ARGUMENTS = 2;

// How long "adb start-server" may take.
constexpr std::chrono::seconds ADB_START_PATIENCE{15};

// A stream's file is kept this long after it was last written, as at the
// desktop.
constexpr std::chrono::hours CAPTURES_KEPT{72};

// The devices of this machine, and the folder their logs are written to.
struct Streams {
  Streams(const std::filesystem::path& i_folder,
          std::unique_ptr<platform::ProgramLoop> i_loop)
      : captures(i_folder, "logcat"),
        transport(platform::AdbLocator::serverPort()),
        launcher(platform::AdbLocator::find(
                     std::nullopt, platform::AdbLocator::environment()),
                 ADB_START_PATIENCE),
        loop(std::move(i_loop)),
        devices(loop->router(), transport, launcher, device::AdbTimes{}) {}
  Streams(const Streams&) = delete;
  Streams& operator=(const Streams&) = delete;
  Streams(Streams&&) = delete;
  Streams& operator=(Streams&&) = delete;
  // The loop stops before the devices end. The host starts it.
  ~Streams() { loop->shutdown(); }

  platform::DiskTempFileStore captures;
  platform::SocketTransport transport;
  platform::ProcessServerLauncher launcher;
  std::unique_ptr<platform::ProgramLoop> loop;  // of the device features
  device::AdbDeviceService devices;             // it uses what is above
};

int serve(const HostOptions& i_options) {
  // First, before anything else uses stdin and stdout.
  auto pipes = platform::StdioPipes::takeOver();
  if (!pipes) {
    std::fprintf(stderr, "iv_logcat_host: %s\n", pipes.error().message.c_str());
    return 1;
  }

  // The caches of a file of this machine are beside it; those of the host's
  // files are under a folder, by their names, if there is one.
  platform::DiskCacheStore disk;
  std::optional<host::RootedCacheStore> rooted;
  if (i_options.cacheFolder) {
    rooted.emplace(disk, *i_options.cacheFolder);
  }
  // The logs of streams are beside their caches too.
  host::VolumeCacheStore caches(
      {.files = i_options.openPaths ? &disk : nullptr,
       .host = rooted ? &*rooted : nullptr,
       .captures = i_options.streams ? &disk : nullptr});
  platform::StdFileSystem files;

  std::optional<Streams> streams;
  if (i_options.streams && i_options.captureFolder) {
    auto loop = platform::ProgramLoop::make();
    if (!loop) {
      std::fprintf(stderr, "iv_logcat_host: %s\n",
                   loop.error().message.c_str());
      return 1;
    }
    streams.emplace(*i_options.captureFolder, std::move(*loop));
    if (const auto pruned = streams->captures.removeOlderThan(
            std::chrono::system_clock::now() - CAPTURES_KEPT);
        !pruned) {
      IV_LOG_WARNING("the old streams were not removed: {}",
                     pruned.error().message);
    }
  }

  const host::HostSettings settings{.threads = i_options.threads,
                                    .openTimeout = i_options.openTimeout,
                                    .logLevel = i_options.logLevel};
  host::HostProgram program(
      **pipes, **pipes,
      {.caches = &caches,
       .disk = i_options.openPaths ? &files : nullptr,
       .streams = {.devices = streams ? &streams->devices : nullptr,
                   .captures = streams ? &streams->captures : nullptr,
                   .loop = streams ? &streams->loop->deviceLoop() : nullptr}},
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
      std::fprintf(stderr, "iv_logcat_host: %s\n%s", options.error().c_str(),
                   iv::engine::HostArguments::usage());
      return iv::engine::EXIT_BAD_ARGUMENTS;
    }
    if (options->help) {
      std::fputs(iv::engine::HostArguments::usage(), stdout);
      return 0;
    }
    return iv::engine::serve(*options);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "iv_logcat_host: %s\n", error.what());
    return 1;
  }
}
