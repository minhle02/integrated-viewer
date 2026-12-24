#include "iv/integrated/app/IntegratedUpdate.h"

#include <utility>
#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::integrated {

mvu::Step<IntegratedUpdate::State, IntegratedUpdate::Out>
IntegratedUpdate::apply(State i_state, const Msg& i_msg) {
  State state = std::move(i_state);
  std::visit(
      mvu::Overloaded{
          [&](const PagePicked& i_picked) {
            if (i_picked.page < PAGE_MAX) {
              state.page = i_picked.page;
            }
          },
      },
      i_msg);
  return {std::move(state), {}};
}

}  // namespace iv::integrated
