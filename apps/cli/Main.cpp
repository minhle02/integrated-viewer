#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <memory>
#include <print>
#include <semaphore>
#include <string>
#include <utility>
#include <vector>

#include "Arguments.h"
#include "CliLogHandler.h"
#include "DeviceCommands.h"
#include "LogPrinter.h"
#include "Provider.h"
#include "Report.h"
#include "iv/base/Log.h"
#include "iv/base/LogHandler.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileRefs.h"

namespace iv::cli {
namespace {

// The filters of the list the engine is given: it never sees a color filter.
std::vector<logcat::Filter> listOf(const logcat::FilterSet& i_filters) {
  std::vector<logcat::Filter> list;
  std::ranges::copy_if(i_filters.filters, std::back_inserter(list),
                       [](const logcat::Filter& i_filter) {
                         return i_filter.kind != logcat::FILTER_KIND_COLOR;
                       });
  return list;
}

// The quick filter as the one filter of its layer, or none if it has no
// condition.
std::vector<logcat::Filter> quickOf(const logcat::Predicate& i_quick) {
  if (i_quick.levels == 0U && !i_quick.pid && !i_quick.tid && !i_quick.tag &&
      !i_quick.message) {
    return {};
  }
  return {logcat::Filter{0U, logcat::FILTER_KIND_POSITIVE, true, i_quick}};
}

// Sends a layer to the engine. False, after saying why, if it is rejected.
bool send(logcat::Engine& i_engine, const logcat::Layer i_layer,
          std::vector<logcat::Filter> i_filters) {
  const auto set = i_engine.post(logcat::SetLayer{i_layer, std::move(i_filters),
                                                  logcat::LAYER_EXTENT_ALL});
  if (!set) {
    const auto& id = set.error().filterId;
    std::println(stderr, "iv_cli: {}: {}",
                 id ? std::format("filter {}", *id) : "quick filter",
                 set.error().error.message);
  }
  return set.has_value();
}

// Sends the filters and the files to the engine. False if either is rejected.
bool open(logcat::Engine& i_engine, const Options& i_options) {
  if (i_options.filters &&
      !(send(i_engine, logcat::LAYER_FILTERS, listOf(*i_options.filters)) &&
        send(i_engine, logcat::LAYER_QUICK,
             quickOf(i_options.filters->quick)))) {
    return false;
  }
  const auto opened = i_engine.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_FILES, i_options.paths)});
  if (!opened) {
    std::println(stderr, "iv_cli: {}", opened.error().error.message);
  }
  return opened.has_value();
}

int32_t run(const Options& i_options) {
  // Declared in the order they depend on each other, so that they are destroyed
  // safely also if something throws.
  const auto files = Provider<ports::FileSystem>::create();
  const auto caches =
      i_options.useCache ? Provider<ports::CacheStore>::create() : nullptr;
  const auto pool = Provider<platform::ThreadPool>::create();
  std::counting_semaphore<> wake(0);
  auto engine = Provider<logcat::Engine>::create(
      logcat::Ports{*files, *pool, nullptr, caches.get()},
      [&wake] { wake.release(); });

  const int32_t status = open(*engine, i_options)
                             ? Report::follow(*engine, wake, i_options)
                             : EXIT_FAILURE;

  engine.reset();
  pool->shutdown();
  return status;
}

int32_t runDevice(const DeviceOptions& i_options) {
  const auto launcher = Provider<ports::ServerLauncher>::create(i_options.adb);
  auto loop = platform::ProgramLoop::make();
  if (!loop) {
    std::fputs("iv_cli: ", stderr);
    std::fputs(loop.error().message.c_str(), stderr);
    std::fputs("\n", stderr);
    return EXIT_FAILURE;
  }
  const auto devices =
      Provider<ports::DeviceService>::create((*loop)->router(), *launcher);
  // A feature of the loop too, so before it starts.
  LogPrinter printer((*loop)->router());
  // After the features, so that the loop stops before they end.
  const platform::ProgramLoop::Running running = (*loop)->start();
  return DeviceCommands::run(*devices, printer, i_options);
}

}  // namespace
}  // namespace iv::cli

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    iv::base::LogHandler::setHandler(
        std::make_shared<iv::cli::CliLogHandler>());
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    std::vector<const char*> words;
    words.reserve(arguments.size());
    for (const std::string& argument : arguments) {
      words.push_back(argument.c_str());
    }
    if (iv::cli::Arguments::isDeviceCommand(words)) {
      const auto device = iv::cli::Arguments::parseDevice(words);
      if (!device) {
        std::fputs(iv::cli::Arguments::usage(), stderr);
        return EXIT_FAILURE;
      }
      return iv::cli::runDevice(*device);
    }
    const auto options = iv::cli::Arguments::parse(words);
    if (!options) {
      std::fputs(iv::cli::Arguments::usage(), stderr);
      return EXIT_FAILURE;
    }
    return iv::cli::run(*options);
  } catch (const std::exception& error) {
    // Logging might itself throw (formatting, allocation); nothing may escape
    // main(), so that is swallowed and fputs, which cannot throw, is kept as
    // the guaranteed path.
    try {
      IV_LOG_FATAL("{}", error.what());
    } catch (...) {
      std::fputs("(not logged) ", stderr);
    }
    std::fputs("iv_cli: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    try {
      IV_LOG_FATAL("unknown error");
    } catch (...) {
      std::fputs("(not logged) ", stderr);
    }
    std::fputs("iv_cli: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
