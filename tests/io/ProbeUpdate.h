#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "FakeReactor.h"
#include "iv/base/Clock.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Overloaded.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Executor.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// A feature of the loop for the router's tests. Each request asks for one
// effect, and the feature tells of each event it gets as a line of news.
struct Connect {
  uint32_t channel = 0U;
};
struct Write {
  uint32_t channel = 0U;
  std::string text;
};
struct Disconnect {
  uint32_t channel = 0U;
};
struct Pause {
  uint32_t channel = 0U;
};
struct Wait {
  uint32_t timer = 0U;
  base::Clock::duration after{};
};
struct Cancel {
  uint32_t timer = 0U;
};
// Doubles a number on an executor, with a lease that comes back.
struct Compute {
  uint32_t value = 0U;
  ExecutorRole on = EXECUTOR_ROLE_CPU;
  std::shared_ptr<uint32_t> lease;
};
struct Computed {
  uint32_t value = 0U;
  std::shared_ptr<uint32_t> lease;
};
// A step that takes this long.
struct Spin {
  base::Clock::duration took{};
};

using ProbeMsg =
    std::variant<ports::IoEvent, TimerFired, Connect, Write, Disconnect, Pause,
                 Wait, Cancel, Compute, Computed, Spin>;

struct ProbeState {
  Reply<ProbeMsg> self;
  std::vector<std::shared_ptr<uint32_t>> leases;  // back from tasks
};

class ComputeTask final : public ports::Task {
 public:
  ComputeTask(Reply<ProbeMsg> i_reply, const uint32_t i_value,
              std::shared_ptr<uint32_t> i_lease)
      : m_reply(std::move(i_reply)),
        m_value(i_value),
        m_lease(std::move(i_lease)) {}
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override {
    m_reply.post(Computed{m_value * 2U, std::move(m_lease)});
  }

 private:
  Reply<ProbeMsg> m_reply;
  uint32_t m_value;
  std::shared_ptr<uint32_t> m_lease;
};

class ProbeUpdate {
 public:
  using State = ProbeState;
  using Msg = ProbeMsg;
  using Event = std::string;
  using Out = std::variant<Effect, Event>;

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg) {
    std::vector<Out> out;
    std::visit(
        mvu::Overloaded{
            [&](ports::IoEvent& i_event) {
              out.emplace_back(describe(i_event));
            },
            [&](const TimerFired& i_fired) {
              out.emplace_back("timer " + std::to_string(i_fired.timer));
            },
            [&](const Connect& i_connect) {
              out.emplace_back(std::in_place_type<Effect>,
                               Open{i_connect.channel, ports::AdbServer{}});
            },
            [&](const Write& i_write) {
              out.emplace_back(
                  std::in_place_type<Effect>,
                  Send{i_write.channel, FakeReactor::bytes(i_write.text)});
            },
            [&](const Disconnect& i_close) {
              out.emplace_back(std::in_place_type<Effect>,
                               Close{i_close.channel});
            },
            [&](const Pause& i_pause) {
              out.emplace_back(std::in_place_type<Effect>,
                               PauseRead{i_pause.channel});
              out.emplace_back(std::in_place_type<Effect>,
                               ResumeRead{i_pause.channel});
            },
            [&](const Wait& i_wait) {
              out.emplace_back(std::in_place_type<Effect>,
                               StartTimer{i_wait.timer, i_wait.after});
            },
            [&](const Cancel& i_cancel) {
              out.emplace_back(std::in_place_type<Effect>,
                               CancelTimer{i_cancel.timer});
            },
            [&](Compute& i_compute) {
              out.emplace_back(
                  std::in_place_type<Effect>,
                  Submit{i_compute.on, std::make_unique<ComputeTask>(
                                           i_state.self, i_compute.value,
                                           std::move(i_compute.lease))});
            },
            [&](Computed& i_computed) {
              i_state.leases.push_back(std::move(i_computed.lease));
              out.emplace_back("computed " + std::to_string(i_computed.value));
            },
            [&](const Spin& i_spin) {
              const base::Clock::time_point until =
                  base::Clock::now() + i_spin.took;
              while (base::Clock::now() < until) {
              }
            },
        },
        i_msg);
    return {std::move(i_state), std::move(out)};
  }

 private:
  static std::string describe(const ports::IoEvent& i_event) {
    return std::visit(
        mvu::Overloaded{
            [](const ports::Opened& i_one) {
              return "opened " + std::to_string(i_one.channel.local);
            },
            [](const ports::Received& i_one) {
              return "received " + std::to_string(i_one.channel.local) + " " +
                     FakeReactor::text(i_one.bytes);
            },
            [](const ports::Sent& i_one) {
              return "sent " + std::to_string(i_one.channel.local);
            },
            [](const ports::Closed& i_one) {
              return "closed " + std::to_string(i_one.channel.local) +
                     (i_one.error ? " " + i_one.error->message : "");
            },
        },
        i_event);
  }
};

}  // namespace iv::io
