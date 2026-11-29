#include "Provider.h"

#include "iv/platform/StdFileSystem.h"

namespace iv::cli {

std::unique_ptr<ports::FileSystem> Provider<ports::FileSystem>::create() {
  return std::make_unique<platform::StdFileSystem>();
}

std::unique_ptr<logcat::Engine> Provider<logcat::Engine>::create(
    const logcat::Ports i_ports) {
  return std::make_unique<logcat::Engine>(i_ports);
}

}  // namespace iv::cli
