#pragma once

// The dependency map of the command-line tool. Only code under apps/ includes
// this header; modules receive dependencies through their constructors.

#include <memory>

#include "iv/logcat/engine/Engine.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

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

template <>
class Provider<ports::Executor> {
 public:
  static std::unique_ptr<ports::Executor> create();
};

template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports);
};

}  // namespace iv::cli
