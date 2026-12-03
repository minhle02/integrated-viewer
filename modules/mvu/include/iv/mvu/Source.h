#pragma once

#include "iv/mvu/Dispatch.h"

namespace iv::mvu {

// Something that has news of its own, such as an engine with events waiting.
template <class Msg>
class Source {
 public:
  virtual ~Source() = default;

  // Sends what is waiting, oldest first. It does not wait for more.
  virtual void poll(const Dispatch<Msg>& i_dispatch) = 0;
};

}  // namespace iv::mvu
