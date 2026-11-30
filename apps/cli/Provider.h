#pragma once

// The dependency map of the command-line tool. Only code under apps/ includes
// this header; modules receive dependencies through their constructors.

#include <functional>
#include <memory>

#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Session.h"
#include "iv/ports/FileSystem.h"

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

}  // namespace iv::cli
