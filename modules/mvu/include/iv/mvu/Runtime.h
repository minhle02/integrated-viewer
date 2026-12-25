#pragma once

#include <cassert>
#include <deque>
#include <functional>
#include <utility>
#include <vector>

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/mvu/Feature.h"
#include "iv/mvu/Source.h"
#include "iv/mvu/Step.h"

namespace iv::mvu {

// Holds the app's state and runs its loop: messages wait in a queue, step
// applies them one at a time, and their commands are carried out.
//
// Everything here, dispatch too, is for one thread. Whatever answers on another
// thread must hand its answer over to this one.
template <Feature Root>
class Runtime {
 public:
  using State = typename Root::State;
  using Msg = typename Root::Msg;
  using Cmd = typename Root::Out;

  // i_effects and the sources must outlive the runtime. i_wake is called when a
  // message is waiting for a step that nothing else would bring about.
  Runtime(State i_initial, EffectRunner<Cmd, Msg>& i_effects,
          std::vector<std::reference_wrapper<Source<Msg>>> i_sources,
          std::function<void()> i_wake)
      : m_state(std::move(i_initial)),
        m_effects(i_effects),
        m_sources(std::move(i_sources)),
        m_wake(std::move(i_wake)) {}
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;

  // Queues a message. The state does not change before the next step, so a
  // view can send while it is drawing from the state.
  void dispatch(Msg i_msg) {
    const bool first = m_queue.empty();
    m_queue.push_back(std::move(i_msg));
    // A step under way takes it in before it returns.
    if (first && !m_stepping) {
      m_wake();
    }
  }

  // Polls the sources, then applies messages and runs their commands, until no
  // message is left. Messages are applied in the order they were queued, so an
  // answer sent by a command comes after those already waiting. Not to be
  // called from a command or a source.
  void step() {
    assert(!m_stepping);
    m_stepping = true;
    const Dispatch<Msg> send = dispatcher();
    for (Source<Msg>& source : m_sources) {
      source.poll(send);
    }
    while (!m_queue.empty()) {
      // apply is pure: the queue does not change before the pop.
      Step<State, Cmd> next =
          Root::apply(std::move(m_state), std::move(m_queue.front()));
      m_queue.pop_front();
      m_state = std::move(next.state);
      for (const Cmd& cmd : next.out) {
        m_effects.run(cmd, send);
      }
    }
    m_stepping = false;
  }

  const State& state() const { return m_state; }

  // Sends to this runtime, and must not outlive it.
  Dispatch<Msg> dispatcher() {
    return Dispatch<Msg>([this](Msg i_msg) { dispatch(std::move(i_msg)); });
  }

 private:
  State m_state;
  EffectRunner<Cmd, Msg>& m_effects;
  std::vector<std::reference_wrapper<Source<Msg>>> m_sources;
  std::function<void()> m_wake;
  std::deque<Msg> m_queue;
  bool m_stepping = false;
};

}  // namespace iv::mvu
