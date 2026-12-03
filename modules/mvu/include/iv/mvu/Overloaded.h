#pragma once

namespace iv::mvu {

// Several lambdas as one, for std::visit of a message. A message type that no
// lambda takes stops the build.
//
//   std::visit(Overloaded{[](const Added& i_msg) {...},
//                         [](const Removed& i_msg) {...}},
//              i_msg);
template <class... Handlers>
class Overloaded : public Handlers... {
 public:
  using Handlers::operator()...;
};

template <class... Handlers>
Overloaded(Handlers...) -> Overloaded<Handlers...>;

}  // namespace iv::mvu
