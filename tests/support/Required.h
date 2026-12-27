#pragma once

#include <optional>
#include <stdexcept>
#include <utility>

namespace iv::testsupport {

// The value of an optional that a test expects to hold one. It throws, so the
// test fails, if the optional is empty.
class Required {
 public:
  template <class T>
  static T& of(std::optional<T>& o_value) {
    if (!o_value) {
      fail();
    }
    return *o_value;
  }

  template <class T>
  static const T& of(const std::optional<T>& i_value) {
    if (!i_value) {
      fail();
    }
    return *i_value;
  }

  template <class T>
  static T of(std::optional<T>&& i_value) {
    if (!i_value) {
      fail();
    }
    return std::move(*i_value);
  }

 private:
  [[noreturn]] static void fail() {
    throw std::logic_error("the test expects a value here");
  }
};

}  // namespace iv::testsupport
