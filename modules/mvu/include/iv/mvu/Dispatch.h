#pragma once

#include <concepts>
#include <functional>
#include <utility>

namespace iv::mvu {

// Where a view or an effect sends its messages. It is cheap to copy, and must
// not outlive what it sends to.
template <class Msg>
class Dispatch {
 public:
  explicit Dispatch(std::function<void(Msg)> i_send)
      : m_send(std::move(i_send)) {}

  void send(Msg i_msg) const { m_send(std::move(i_msg)); }

  // A dispatcher for a part of the app that has messages of its own. What it
  // sends arrives wrapped: Wrapper is a struct with one field, msg.
  template <class Wrapper>
    requires std::constructible_from<Msg, Wrapper>
  Dispatch<decltype(Wrapper::msg)> child() const {
    return Dispatch<decltype(Wrapper::msg)>(
        [send = m_send](decltype(Wrapper::msg) i_msg) {
          send(Msg(Wrapper{std::move(i_msg)}));
        });
  }

 private:
  std::function<void(Msg)> m_send;
};

}  // namespace iv::mvu
