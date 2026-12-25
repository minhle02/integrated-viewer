#pragma once

// The dependency map of the desktop app. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/KvBackend.h"
#include "iv/ports/ServerLauncher.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Window.h"

namespace iv::io {
class Router;
}  // namespace iv::io

namespace iv::desktop {

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create();
};

// What the engine opens files through: those of the disk go to i_disk, and the
// captures to their store, if there is one. Both must outlive it.
template <>
class Provider<platform::RoutedFileSystem> {
 public:
  static std::unique_ptr<platform::RoutedFileSystem> create(
      ports::FileSystem& i_disk, ports::TempFileStore* const i_captures);
};

// The settings of a profile, as files of a folder that the system gives to
// applications. It fails if the system gives none.
template <>
class Provider<ports::KvBackend> {
 public:
  static std::expected<std::unique_ptr<ports::KvBackend>, base::Error> create(
      std::string_view i_profile);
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

// Creating a window can fail, such as where there is no display. i_title
// names it.
template <>
class Provider<ui::Window> {
 public:
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const bool i_visible, const std::string& i_title);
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

// Where streams are written: temp-live-run, beside the program.
template <>
class Provider<ports::TempFileStore> {
 public:
  // The folder itself.
  static std::filesystem::path folder();
  static std::unique_ptr<ports::TempFileStore> create();
};

// The streams of the devices' logs, written into the captures. Both ports must
// outlive it, and it the engine that follows its files.
template <>
class Provider<logcat::CaptureService> {
 public:
  // Its ingest is a feature of i_router's loop.
  static std::unique_ptr<logcat::CaptureService> create(
      io::Router& o_router, ports::DeviceService& i_devices,
      ports::TempFileStore& i_captures, std::function<void()> i_wake);
};

}  // namespace iv::desktop
