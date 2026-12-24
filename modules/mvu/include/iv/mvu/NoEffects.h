#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::mvu {

// The command of a feature that asks for nothing to be done. Its apply never
// gives one.
struct NoCmd {};

// The effects of such a feature: there is nothing to carry out.
template <class Msg>
class NoEffects final : public EffectRunner<NoCmd, Msg> {
 public:
  void run(const NoCmd& /*i_cmd*/,
           const Dispatch<Msg>& /*i_dispatch*/) override {}
};

}  // namespace iv::mvu
