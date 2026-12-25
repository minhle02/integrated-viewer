#pragma once

#include <cstdint>
#include <exception>
#include <functional>
#include <utility>

#include "iv/base/Handler.h"

namespace iv::base {

// A Handler of numbers that passes each one to a function, for tests.
class RecordingHandler final : public Handler<uint32_t> {
 public:
  explicit RecordingHandler(std::function<void(uint32_t)> i_function)
      : m_function(std::move(i_function)) {}

  void handle(const uint32_t i_message) noexcept override {
    try {
      m_function(i_message);
    } catch (...) {
      std::terminate();
    }
  }

 private:
  std::function<void(uint32_t)> m_function;
};

}  // namespace iv::base
