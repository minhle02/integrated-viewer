#pragma once

// The dependency map of the web app. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <functional>
#include <memory>

#include "iv/base/Error.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileSystem.h"
#include "iv/ui/Window.h"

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
class Provider<platform::BrowserFilePicker> {
 public:
  static std::unique_ptr<platform::BrowserFilePicker> create(
      platform::PickedFiles& o_files);
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create(
      const platform::PickedFiles& i_files);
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
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create();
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

}  // namespace iv::web
