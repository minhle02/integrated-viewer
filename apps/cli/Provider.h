#pragma once

// The dependency map of the command-line tool. Only code under apps/ includes
// this header; modules receive dependencies through their constructors.

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "iv/adb/Transport.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Session.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::platform {
class ThreadPool;
}  // namespace iv::platform

namespace iv::cli {

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create();
};

// The concrete pool, because the app has to shut it down.
template <>
class Provider<platform::ThreadPool> {
 public:
  static std::unique_ptr<platform::ThreadPool> create();
};

template <>
class Provider<logcat::InputManager> {
 public:
  static std::unique_ptr<logcat::InputManager> create(logcat::Looper& i_looper);
};

template <>
class Provider<logcat::Session> {
 public:
  static std::unique_ptr<logcat::Session> create(
      const logcat::Ports i_ports, std::shared_ptr<logcat::Looper> i_looper,
      std::function<void()> i_wake);
};

template <>
class Provider<adb::Transport> {
 public:
  static std::unique_ptr<adb::Transport> create();
};

template <>
class Provider<ports::ServerLauncher> {
 public:
  // i_adb is the program to use, or nothing to look for one.
  static std::unique_ptr<ports::ServerLauncher> create(
      const std::optional<std::filesystem::path>& i_adb);
};

template <>
class Provider<ports::DeviceService> {
 public:
  static std::unique_ptr<ports::DeviceService> create(
      adb::Transport& i_transport, ports::ServerLauncher& i_launcher);
};

}  // namespace iv::cli
