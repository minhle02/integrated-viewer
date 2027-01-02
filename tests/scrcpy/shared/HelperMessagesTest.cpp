// The messages between the app and the helper of a mirror source.
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <format>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

#include "MirrorMessages.h"
#include "SampleInputs.h"
#include "iv/scrcpy/shared/HelperMessages.h"

namespace iv::scrcpy {
namespace {

namespace fb = iv::mirror::fb;

std::string nameOf(const fb::TouchAction i_action) {
  return i_action == fb::TouchAction::Down ? "down"
         : i_action == fb::TouchAction::Up ? "up"
                                           : "move";
}

std::string nameOf(const fb::KeyAction i_action) {
  return i_action == fb::KeyAction::Down ? "down" : "up";
}

std::string quoted(const std::string& i_text) {
  std::string out = "\"";
  for (const char letter : i_text) {
    if (letter == '"') {
      out.push_back('\\');
    }
    out.push_back(letter);
  }
  return out + "\"";
}

// The input as its line in inputs.jsonl, with the names of IvInput.
std::string lineOf(const fb::MirrorInput& i_input) {
  if (const auto* const touch = i_input.input_as_Touch()) {
    return std::format(
        R"({{"type":"touch","action":"{}","pointerId":{},"x":{},"y":{},)"
        R"("videoWidth":{},"videoHeight":{}}})",
        nameOf(touch->action()), touch->pointer_id(), touch->x(), touch->y(),
        touch->video_width(), touch->video_height());
  }
  if (const auto* const scroll = i_input.input_as_Scroll()) {
    return std::format(
        R"({{"type":"scroll","x":{},"y":{},"videoWidth":{},"videoHeight":{},)"
        R"("dx":{},"dy":{},"buttons":{}}})",
        scroll->x(), scroll->y(), scroll->video_width(), scroll->video_height(),
        scroll->dx(), scroll->dy(), scroll->buttons());
  }
  if (const auto* const key = i_input.input_as_Key()) {
    return std::format(
        R"({{"type":"key","action":"{}","keycode":{},"repeat":{},"meta":{}}})",
        nameOf(key->action()), key->keycode(), key->repeat(), key->meta());
  }
  if (const auto* const text = i_input.input_as_Text()) {
    return std::format(R"({{"type":"text","text":{}}})",
                       quoted(text->text()->str()));
  }
  if (const auto* const back = i_input.input_as_BackOrScreenOn()) {
    return std::format(R"({{"type":"backOrScreenOn","action":"{}"}})",
                       nameOf(back->action()));
  }
  return "no input";
}

TEST_CASE("HelperMessages: each input has the fields and values of the web") {
  std::ifstream file(IV_SAMPLE_INPUTS);
  REQUIRE(file);
  for (const ControlMessage& message : SampleInputs::all()) {
    std::string line;
    REQUIRE(std::getline(file, line));
    const auto bytes = HelperMessages::input(message);
    const auto* const input = MirrorMessages::read(bytes).body_as_MirrorInput();
    REQUIRE(input != nullptr);
    CHECK(lineOf(*input) == line);
  }
  std::string rest;
  CHECK_FALSE(std::getline(file, rest));
}

TEST_CASE("HelperMessages: the messages that begin a channel") {
  const auto list = HelperMessages::listDisplays("R1");
  REQUIRE(MirrorMessages::read(list).body_as_ListDisplays() != nullptr);
  CHECK(MirrorMessages::read(list).body_as_ListDisplays()->serial()->str() ==
        "R1");
  const auto open = HelperMessages::openMirror("R1", 2U);
  const auto* const mirror = MirrorMessages::read(open).body_as_OpenMirror();
  REQUIRE(mirror != nullptr);
  CHECK(mirror->serial()->str() == "R1");
  CHECK(mirror->display() == 2U);
}

TEST_CASE("HelperMessages: what the app does not use, and what is no message") {
  CHECK_FALSE(HelperMessages::read(std::vector<std::byte>(20U)).has_value());
  const auto link = HelperMessages::read(MirrorMessages::link());
  REQUIRE(link.has_value());
  CHECK((link && std::holds_alternative<HelperOther>(*link)));
}

}  // namespace
}  // namespace iv::scrcpy
