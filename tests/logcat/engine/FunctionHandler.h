#pragma once

#include <cstdint>
#include <exception>
#include <functional>
#include <utility>
#include <variant>

#include "iv/logcat/engine/Handler.h"
#include "iv/logcat/engine/Request.h"

namespace iv::logcat {

// A Handler that passes each request to a function, for tests.
class FunctionHandler final : public Handler {
 public:
  explicit FunctionHandler(std::function<void(const Request&)> i_function)
      : m_function(std::move(i_function)) {}

  void handle(Message i_message) noexcept override {
    try {
      m_function(std::get<Request>(i_message));
    } catch (...) {
      std::terminate();
    }
  }

  // A request that can be told apart by its number.
  static Request numbered(const uint32_t i_number) {
    return FetchRows{uint64_t{0}, i_number};
  }

  static uint32_t numberOf(const Request& i_request) {
    return std::get<FetchRows>(i_request).count;
  }

 private:
  std::function<void(const Request&)> m_function;
};

}  // namespace iv::logcat
