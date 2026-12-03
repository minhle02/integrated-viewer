#pragma once

// The dependency map of the desktop app. Only code under apps/ includes this
// header; modules receive dependencies through their constructors.

#include <expected>
#include <functional>
#include <memory>

#include "iv/base/Error.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileSystem.h"
#include "iv/ui/Window.h"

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

// The concrete pool, because the app has to shut it down.
template <>
class Provider<platform::ThreadPool> {
 public:
  static std::unique_ptr<platform::ThreadPool> create();
};

// Creating a window can fail, such as where there is no display.
template <>
class Provider<ui::Window> {
 public:
  static std::expected<std::unique_ptr<ui::Window>, base::Error> create(
      const bool i_visible);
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

}  // namespace iv::desktop
