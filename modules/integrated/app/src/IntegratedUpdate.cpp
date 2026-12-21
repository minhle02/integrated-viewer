#include "iv/integrated/app/IntegratedUpdate.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::integrated {

bool IntegratedUpdate::canChange(const State& i_state) {
  return i_state.active.none();
}

bool IntegratedUpdate::isReady(const State& i_state,
                               const std::string& i_serial) {
  return std::ranges::any_of(
      i_state.devices, [&](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

mvu::Step<IntegratedUpdate::State, IntegratedUpdate::Out>
IntegratedUpdate::apply(State i_state, const Msg& i_msg) {
  State state = std::move(i_state);
  std::vector<Out> out;
  std::visit(
      mvu::Overloaded{
          [&](const DevicePicked& i_picked) {
            if (!isReady(state, i_picked.serial) ||
                state.chosen == i_picked.serial) {
              return;
            }
            if (canChange(state)) {
              state.chosen = i_picked.serial;
              return;
            }
            // The dialog asks.
            state.pending = i_picked.serial;
          },
          [&](const ChangeConfirmed&) {
            if (!state.pending) {
              return;
            }
            state.chosen = std::exchange(state.pending, std::nullopt);
            // The hand-over gives the device to each widget as it stops.
            out.emplace_back(StopWidgets{state.active});
          },
          [&](const ChangeCancelled&) { state.pending.reset(); },
          [&](const DevicesRetryPressed&) { out.emplace_back(RetryDevices{}); },
          [&](const PagePicked& i_picked) {
            if (i_picked.page < PAGE_MAX) {
              state.page = i_picked.page;
            }
          },
          [&](const ThemePicked& i_picked) {
            if (i_picked.theme < THEME_CHOICE_MAX) {
              state.theme = i_picked.theme;
            }
          },
          [&](const DevicesChanged& i_changed) {
            state.devices = i_changed.snapshot.devices;
            state.devicesError = i_changed.snapshot.error;
            if (state.pending && !isReady(state, *state.pending)) {
              state.pending.reset();
            }
            // As each feature does: a device that is gone stays only while it
            // is used.
            if (state.chosen && canChange(state) &&
                !isReady(state, *state.chosen) && !state.devicesError) {
              state.chosen.reset();
            }
            // As the logcat stream does: the only ready device is chosen, if
            // none is.
            const auto ready = [](const ports::Device& i_device) {
              return i_device.status == ports::DEVICE_STATUS_READY;
            };
            if (!state.chosen && canChange(state) && !state.devicesError &&
                std::ranges::count_if(state.devices, ready) == 1) {
              state.chosen = std::ranges::find_if(state.devices, ready)->serial;
            }
          },
          [&](const WidgetsChanged& i_changed) {
            state.active = i_changed.active;
          },
      },
      i_msg);
  return {std::move(state), std::move(out)};
}

}  // namespace iv::integrated
