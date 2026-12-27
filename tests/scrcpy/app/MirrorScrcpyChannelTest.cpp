#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/scrcpy/app/MirrorScrcpyChannel.h"

namespace iv::scrcpy {

namespace {

// A channel whose messages are kept, over a state that the test sets.
struct Kept {
  std::vector<MirrorMsg> sent;
  MirrorState state;
  MirrorScrcpyChannel channel{mvu::Dispatch<MirrorMsg>([this](MirrorMsg i_msg) {
                                sent.push_back(std::move(i_msg));
                              }),
                              [this]() -> const MirrorState& { return state; }};
};

}  // namespace

TEST_CASE("MirrorScrcpyChannel: it is ready while the mirror runs") {
  Kept kept;
  CHECK_FALSE(kept.channel.ready());
  kept.state.phase = MirrorStarting{};
  CHECK_FALSE(kept.channel.ready());
  kept.state.phase = MirrorRunning{"Pixel"};
  CHECK(kept.channel.ready());
  kept.state.phase = MirrorStopped{};
  CHECK_FALSE(kept.channel.ready());
}

TEST_CASE("MirrorScrcpyChannel: the display is that of the picture") {
  Kept kept;
  CHECK(kept.channel.display() == plugin::ScreenInfo{});
  kept.state.videoWidth = 540U;
  kept.state.videoHeight = 1200U;
  CHECK(kept.channel.display() == plugin::ScreenInfo{540U, 1200U});
  // The list of displays is larger than the video, and turned.
  kept.state.displayId = 0U;
  kept.state.displays = {{0U, 2400U, 1080U, std::nullopt}};
  CHECK(kept.channel.display() == plugin::ScreenInfo{1080U, 2400U});
}

TEST_CASE("MirrorScrcpyChannel: a key is a PluginKey") {
  Kept kept;
  kept.channel.key(plugin::KEY_ACTION_UP, 24U);
  REQUIRE(kept.sent.size() == 1U);
  const auto* const key = std::get_if<PluginKey>(&kept.sent[0]);
  REQUIRE(key != nullptr);
  CHECK(key->action == KEY_ACTION_UP);
  CHECK(key->code == 24U);
}

TEST_CASE("MirrorScrcpyChannel: the touch actions are mapped by name") {
  // The plugins number MOVE 1 and UP 2. Android has UP 1 and MOVE 2.
  Kept kept;
  kept.channel.touch(plugin::TOUCH_ACTION_DOWN, 10.0F, 20.0F, 4U);
  kept.channel.touch(plugin::TOUCH_ACTION_MOVE, 30.0F, 40.0F, 4U);
  kept.channel.touch(plugin::TOUCH_ACTION_UP, 50.0F, 60.0F, 4U);
  REQUIRE(kept.sent.size() == 3U);
  const auto* const down = std::get_if<PluginTouch>(&kept.sent[0]);
  const auto* const move = std::get_if<PluginTouch>(&kept.sent[1]);
  const auto* const up = std::get_if<PluginTouch>(&kept.sent[2]);
  REQUIRE(down != nullptr);
  REQUIRE(move != nullptr);
  REQUIRE(up != nullptr);
  CHECK(down->action == TOUCH_ACTION_DOWN);
  CHECK(move->action == TOUCH_ACTION_MOVE);
  CHECK(up->action == TOUCH_ACTION_UP);
  CHECK(move->x == 30.0F);
  CHECK(move->y == 40.0F);
  CHECK(move->pointer == 4U);
}

TEST_CASE("MirrorScrcpyChannel: text is a PluginText") {
  Kept kept;
  kept.channel.text("hi");
  REQUIRE(kept.sent.size() == 1U);
  const auto* const text = std::get_if<PluginText>(&kept.sent[0]);
  REQUIRE(text != nullptr);
  CHECK(text->utf8 == "hi");
}

}  // namespace iv::scrcpy
