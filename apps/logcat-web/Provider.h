#pragma once

// The dependency map of the web app. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/BrowserKvBackend.h"
#include "iv/platform/BrowserRemote.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/platform/RemoteHostFiles.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/KvBackend.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Window.h"

namespace iv::io {
class Router;
}  // namespace iv::io

namespace iv::web {

template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<platform::PickedFiles> {
 public:
  static std::unique_ptr<platform::PickedFiles> create();
};

template <>
class Provider<platform::RemoteHostFiles> {
 public:
  static std::unique_ptr<platform::RemoteHostFiles> create();
};

template <>
class Provider<platform::BrowserFilePicker> {
 public:
  static std::unique_ptr<platform::BrowserFilePicker> create(
      platform::PickedFiles& o_files);
};

template <>
class Provider<platform::RoutedFileSystem> {
 public:
  // What the engine opens files through: the picked files go to i_picked, and
  // the captures to their store, if there is one. Both must outlive it.
  static std::unique_ptr<platform::RoutedFileSystem> create(
      ports::FileSystem& i_picked, ports::TempFileStore* i_captures);
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create(
      const platform::PickedFiles& i_files);
};

// The concrete store, because the app clears it when it starts.
template <>
class Provider<platform::OpfsCacheStore> {
 public:
  static std::unique_ptr<platform::OpfsCacheStore> create();
};

// The settings of a profile, as entries of the page's localStorage, named
// iv:<profile>:<section>.
template <>
class Provider<ports::KvBackend> {
 public:
  static std::unique_ptr<ports::KvBackend> create(std::string_view i_profile);
};

template <>
class Provider<platform::ThreadPool> {
 public:
  static std::unique_ptr<platform::ThreadPool> create();
};

// Creating a window can fail, such as where there is no WebGL.
template <>
class Provider<ui::Window> {
 public:
  // i_title names the tab.
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const std::string& i_title);
};

// An engine in this process. It starts its thread when it is created. i_ports
// must outlive it, so destroy it before shutting the pool down.
template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
                                                std::function<void()> i_wake);
  // An engine that the page's host runs, reached through i_remote, which must
  // outlive it.
  static std::unique_ptr<logcat::Engine> create(
      platform::BrowserRemote& i_remote, std::function<void()> i_wake);
};

// The page's connection to an engine that its host runs, through
// window.ivRemote, if the page offers one.
template <>
class Provider<platform::BrowserRemote> {
 public:
  static std::unique_ptr<platform::BrowserRemote> create();
};

// The host's files of that engine, as window.ivRemote lists them.
template <>
class Provider<platform::RemoteFilePicker> {
 public:
  static std::unique_ptr<platform::RemoteFilePicker> create();
};

// The page's connections to an adb server, through window.ivAdbHost.
template <>
class Provider<adb::Transport> {
 public:
  static std::unique_ptr<adb::Transport> create();
};

// The server is the host's to run, so the service starts none.
template <>
class Provider<ports::DeviceService> {
 public:
  // Its watch is a feature of i_router's loop.
  static std::unique_ptr<ports::DeviceService> create(
      io::Router& o_router, adb::Transport& i_transport);
};

// Where streams are written: temp-live-run, in the origin's private file
// system.
template <>
class Provider<ports::TempFileStore> {
 public:
  // The folder, at the root of the private file system, which is also the first
  // part of the path of each capture.
  static std::filesystem::path folder();
  static std::unique_ptr<ports::TempFileStore> create();

  // Where the files made to be downloaded are kept, in a folder of its own.
  static std::filesystem::path savesFolder();
  static std::unique_ptr<ports::TempFileStore> createSaves();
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

}  // namespace iv::web
