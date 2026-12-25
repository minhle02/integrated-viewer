#pragma once

// The dependency map of the command-line tool. Only code under apps/ includes
// this header; modules receive dependencies through their constructors.

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "iv/adb/Transport.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::io {
class Router;
}  // namespace iv::io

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
// Caches beside the files they are of.
template <>
class Provider<ports::CacheStore> {
 public:
  static std::unique_ptr<ports::CacheStore> create();
};

template <>
class Provider<platform::ThreadPool> {
 public:
  static std::unique_ptr<platform::ThreadPool> create();
};

// An engine in this process. It starts its thread when it is created. i_ports
// must outlive it, so destroy it before shutting the pool down.
template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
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
  // Its watch is a feature of i_router's loop.
  static std::unique_ptr<ports::DeviceService> create(
      io::Router& o_router, adb::Transport& i_transport,
      ports::ServerLauncher& i_launcher);
};

}  // namespace iv::cli
