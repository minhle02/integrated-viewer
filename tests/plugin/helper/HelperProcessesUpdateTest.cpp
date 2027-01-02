// The processes of the helpers alone, with no loop: the test gives the
// messages and the events of the channels, and looks at what the update asks
// for and tells. HelperHubTest checks the hub on a router.
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "iv/plugin/helper/HelperProcessesUpdate.h"

namespace iv::plugin {
namespace {

using Update = HelperProcessesUpdate;
using Out = Update::Out;

constexpr uint32_t HELPER = 7U;

ports::ChannelKey keyOf(const uint32_t i_helper) {
  ports::ChannelKey key;
  key.local = i_helper;
  return key;
}

class Rig {
 public:
  std::vector<Out> apply(Update::Msg i_msg) {
    auto step = Update::apply(std::move(state), std::move(i_msg));
    state = std::move(step.state);
    return std::move(step.out);
  }
  std::vector<Out> event(ports::IoEvent i_event) {
    return apply(
        Update::Msg{std::in_place_type<ports::IoEvent>, std::move(i_event)});
  }
  std::vector<Out> write(std::string i_bytes, const bool i_ends = false) {
    return apply(HelperWrite{HELPER, std::move(i_bytes), i_ends});
  }
  // Starts the helper, and opens its channel.
  void open() {
    ports::Process process;
    process.program = "/bin/cat";
    static_cast<void>(apply(HelperStart{HELPER, std::move(process)}));
    static_cast<void>(event(ports::Opened{keyOf(HELPER)}));
  }

  HelperProcessesState state;
};

// Whether T is one of the variant's types.
template <class T, class Variant>
struct IsOneOf;
template <class T, class... Types>
struct IsOneOf<T, std::variant<Types...>>
    : std::bool_constant<(std::is_same_v<T, Types> || ...)> {};

// The T of an output: an effect or news. Null: another one.
template <class T>
const T* asOne(const Out& i_out) {
  if constexpr (IsOneOf<T, io::Effect>::value) {
    const auto* const effect = std::get_if<io::Effect>(&i_out);
    return effect != nullptr ? std::get_if<T>(effect) : nullptr;
  } else {
    const auto* const news = std::get_if<HelperProcessesNews>(&i_out);
    return news != nullptr ? std::get_if<T>(news) : nullptr;
  }
}

template <class T>
size_t countOf(const std::vector<Out>& i_out) {
  return static_cast<size_t>(std::ranges::count_if(
      i_out, [](const Out& i_one) { return asOne<T>(i_one) != nullptr; }));
}

template <class T>
const T& first(const std::vector<Out>& i_out) {
  const T* found = nullptr;
  for (const Out& out : i_out) {
    found = asOne<T>(out);
    if (found != nullptr) {
      break;
    }
  }
  REQUIRE(found != nullptr);
  return *found;
}

}  // namespace

TEST_CASE("HelperProcessesUpdate: a start opens a process channel apart") {
  Rig rig;
  ports::Process process;
  process.program = "/bin/cat";
  const auto out = rig.apply(HelperStart{HELPER, std::move(process)});
  const auto& open = first<io::Open>(out);
  CHECK(open.channel == HELPER);
  const auto& opened = std::get<ports::Process>(open.to);
  CHECK(opened.separateErrors);
  CHECK(opened.ownGroup);
  // The same helper twice opens once.
  CHECK(rig.apply(HelperStart{HELPER, ports::Process{}}).empty());
}

TEST_CASE(
    "HelperProcessesUpdate: the input waits for the open, then one write at a "
    "time") {
  Rig rig;
  ports::Process process;
  process.program = "/bin/cat";
  static_cast<void>(rig.apply(HelperStart{HELPER, std::move(process)}));
  CHECK(countOf<io::Send>(rig.write("ab")) == 0U);
  auto out = rig.event(ports::Opened{keyOf(HELPER)});
  CHECK(countOf<HelperOpened>(out) == 1U);
  REQUIRE(countOf<io::Send>(out) == 1U);
  CHECK(first<io::Send>(out).bytes.size() == 2U);

  CHECK(countOf<io::Send>(rig.write("cd", true)) == 0U);  // one write waits
  out = rig.event(ports::Sent{keyOf(HELPER)});
  CHECK(countOf<io::Send>(out) == 1U);
  CHECK(countOf<io::CloseInput>(out) == 1U);
  CHECK(countOf<HelperSent>(out) == 0U);
  out = rig.event(ports::Sent{keyOf(HELPER)});
  CHECK(countOf<HelperSent>(out) == 1U);
  CHECK(countOf<io::CloseInput>(out) == 0U);
}

TEST_CASE("HelperProcessesUpdate: an end of the input with no bytes") {
  Rig rig;
  rig.open();
  const auto out = rig.write("", true);
  CHECK(countOf<io::Send>(out) == 0U);
  CHECK(countOf<io::CloseInput>(out) == 1U);
  CHECK(countOf<HelperSent>(out) == 1U);
}

TEST_CASE("HelperProcessesUpdate: the output and the errors are told apart") {
  Rig rig;
  rig.open();
  auto out = rig.event(ports::Received{keyOf(HELPER), {std::byte{1}}, true});
  CHECK(first<HelperOutput>(out).errors);
  out = rig.event(ports::Received{keyOf(HELPER), {std::byte{2}}, false});
  CHECK_FALSE(first<HelperOutput>(out).errors);
}

TEST_CASE("HelperProcessesUpdate: a full queue pauses the reads") {
  Rig rig;
  rig.open();
  CHECK(countOf<io::PauseRead>(rig.apply(HelperFill{HELPER, true})) == 1U);
  CHECK(countOf<io::ResumeRead>(rig.apply(HelperFill{HELPER, false})) == 1U);
  CHECK(rig.apply(HelperFill{HELPER + 1U, true}).empty());
}

TEST_CASE(
    "HelperProcessesUpdate: the end tells the exit code, and forgets the "
    "helper") {
  Rig rig;
  rig.open();
  const auto out = rig.event(ports::Closed{keyOf(HELPER), std::nullopt, 2});
  CHECK(first<HelperEnded>(out).exitCode == 2);
  CHECK_FALSE(first<HelperEnded>(out).error);
  CHECK(rig.state.helpers.empty());
  // A late event of it is dropped.
  CHECK(
      rig.event(ports::Received{keyOf(HELPER), {std::byte{1}}, false}).empty());
}

TEST_CASE("HelperProcessesUpdate: a close of the app closes the channel once") {
  Rig rig;
  rig.open();
  CHECK(countOf<io::Close>(rig.apply(HelperClose{HELPER})) == 1U);
  CHECK(rig.apply(HelperClose{HELPER}).empty());
}

}  // namespace iv::plugin

namespace iv::plugin {

TEST_CASE(
    "HelperProcessesUpdate: a helper serves adb once all of its input is "
    "written") {
  Rig rig;
  rig.open();
  CHECK(countOf<io::Send>(rig.write("config")) == 1U);
  CHECK(countOf<io::ServeAdb>(rig.apply(HelperServeAdb{HELPER})) == 0U);
  const auto out = rig.event(ports::Sent{keyOf(HELPER)});
  REQUIRE(countOf<io::ServeAdb>(out) == 1U);
  CHECK(first<io::ServeAdb>(out).channel == HELPER);
  // Once only.
  CHECK(countOf<io::ServeAdb>(rig.event(ports::Sent{keyOf(HELPER)})) == 0U);
  CHECK(first<io::UseAdb>(rig.apply(HelperUseAdb{true})).remote);
}

TEST_CASE("HelperProcessesUpdate: what a helper says of its source is news") {
  Rig rig;
  rig.open();
  const auto out = rig.event(ports::Received{
      .channel = keyOf(HELPER), .bytes = {std::byte{1}}, .sourceStatus = true});
  REQUIRE(out.size() == 1U);
  const auto& news = std::get<HelperProcessesNews>(out.front());
  CHECK(std::get<HelperAdbStatus>(news).connected);
}

TEST_CASE("HelperProcessesUpdate: a helper serves mirrors, until the drop") {
  Rig rig;
  ports::Process process;
  process.program = "/bin/cat";
  static_cast<void>(rig.apply(HelperStart{HELPER, std::move(process)}));
  CHECK(countOf<io::ServeService>(rig.apply(HelperServeMirrors{HELPER})) == 0U);
  const auto out = rig.event(ports::Opened{keyOf(HELPER)});
  CHECK(first<io::ServeService>(out).channel == HELPER);
  CHECK(first<io::ServeService>(out).service == ports::HelperService::MIRROR);
  CHECK(countOf<io::ServeAdb>(out) == 0U);
  CHECK_FALSE(first<io::ServeService>(rig.apply(HelperDropMirrors{}))
                  .channel.has_value());
}

}  // namespace iv::plugin
