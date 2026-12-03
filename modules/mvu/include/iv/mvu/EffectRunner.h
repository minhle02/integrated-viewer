#pragma once

#include "iv/mvu/Dispatch.h"

namespace iv::mvu {

// Carries out commands. It is the only part that acts on the world.
template <class Cmd, class Msg>
class EffectRunner {
 public:
  virtual ~EffectRunner() = default;

  // Does what i_cmd says, without waiting for anything slow. An answer is sent
  // to i_dispatch, now or later.
  virtual void run(const Cmd& i_cmd, const Dispatch<Msg>& i_dispatch) = 0;
};

}  // namespace iv::mvu
