#pragma once

#include <concepts>
#include <utility>

#include "iv/mvu/Step.h"

namespace iv::mvu {

// A part of the app with state of its own: a class with the types State, Msg
// and Out, and
//
//   static Step<State, Out> apply(State i_state, const Msg& i_msg);
//
// apply is the only thing that changes the state. It does nothing else: what it
// wants done, it puts in Out. The root of an app is a feature too, whose Out is
// its commands.
//
// The message comes as an rvalue, so apply may also take it as Msg&& and move
// out of it, as a feature does whose messages give back things on lease.
//
// This is a C++20 concept: a compile-time check that a type has these members.
template <class F>
concept Feature = requires(typename F::State i_state, typename F::Msg&& i_msg) {
  typename F::Out;
  {
    F::apply(std::move(i_state), std::move(i_msg))
  } -> std::same_as<Step<typename F::State, typename F::Out>>;
};

}  // namespace iv::mvu
