// The AAOS plugin that ships with the app, loaded from the assets folder.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::plugin {
namespace {

template <class Node>
const Node& at(const GridLayout& i_grid, const size_t i_index) {
  REQUIRE(i_grid.cells.at(i_index) != nullptr);
  return std::get<Node>(i_grid.cells.at(i_index)->node);
}

std::string shellOf(const IconButton& i_button) {
  const auto* const shell = std::get_if<ShellForm>(&i_button.press);
  REQUIRE(shell != nullptr);
  return shell->command;
}

// The place of the plugin with the id in the host: its slot.
uint32_t slotOf(const PluginHost& i_host, const std::string& i_id) {
  const auto plugins = i_host.plugins();
  uint32_t slot = 0U;
  while (slot < plugins.size() && plugins[slot]->manifest().id != i_id) {
    ++slot;
  }
  INFO("no plugin " << i_id);
  REQUIRE(slot < plugins.size());
  return slot;
}

std::filesystem::path examplesOfApi2() {
  return std::filesystem::path(IV_ASSET_DIR).parent_path() / "docs" /
         "features" / "plugins-v2" / "examples";
}

// Gives the task of the press, if it did not end at once.
std::optional<uint64_t> pressAt(LuaPlugin& o_plugin, const size_t i_index,
                                PluginDevice& o_device) {
  const auto& column = std::get<GridLayout>(o_plugin.root().node);
  const auto& tools = at<GridLayout>(column, 0U);
  return o_plugin.call(
      std::get<FunctionRef>(at<IconButton>(tools, i_index).press), o_device,
      {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
}

// A canvas that keeps the texts only.
class TextCanvas final : public CustomCanvas {
 public:
  std::vector<std::string> texts;

  void line(float, float, float, float, const DrawStyle&) override {}
  void rect(float, float, float, float, const DrawStyle&) override {}
  void circle(float, float, float, const DrawStyle&) override {}
  void arc(float, float, float, float, float, const DrawStyle&) override {}
  void text(float, float, const std::string_view i_utf8,
            const DrawStyle&) override {
    texts.emplace_back(i_utf8);
  }
  void icon(float, float, std::string_view, const DrawStyle&) override {}
  HitResult hit(std::string_view, float, float, float, float) override {
    return {};
  }
  MouseInArea mouse() override { return {}; }
};

// The lines of the plugin's second card, a Custom area.
std::vector<std::string> cardTexts(LuaPlugin& o_plugin,
                                   PluginDevice& o_device) {
  const auto& column = std::get<GridLayout>(o_plugin.root().node);
  REQUIRE(column.cells.size() == 2U);
  TextCanvas canvas;
  o_plugin.drawCustom(std::get<Custom>(column.cells.at(1U)->node), canvas,
                      o_device);
  return canvas.texts;
}

}  // namespace

TEST_CASE("The AAOS plugin loads, with the parts of its two cards") {
  const PluginHost host({std::filesystem::path(IV_ASSET_DIR) / "plugins"});
  const LuaPlugin& plugin = *host.plugins()[slotOf(host, "aaos")];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().name == "AAOS controls");

  const auto& column = std::get<GridLayout>(plugin.root().node);
  REQUIRE(column.cells.size() == 2U);

  // The knob card: the rotary, and three keys under it.
  const auto& ccp = at<GridLayout>(column, 0U);
  CHECK(ccp.title == "CCP KNOB");
  const auto& knob = at<RotaryControl>(ccp, 0U);
  CHECK(knob.nudges == 8U);
  CHECK(std::get<ShellForm>(knob.actions.center).command ==
        "cmd car_service inject-key 23");
  CHECK(std::get<ShellForm>(knob.actions.clockwise).command ==
        "cmd car_service inject-rotary -c true");
  CHECK(std::get<ShellForm>(knob.actions.counterClockwise).command ==
        "cmd car_service inject-rotary -c false");
  CHECK(std::holds_alternative<FunctionRef>(knob.actions.nudgeAll));
  const auto& keys = at<GridLayout>(ccp, 1U);
  REQUIRE(keys.cells.size() == 3U);
  CHECK(at<IconButton>(keys, 0U).text == "Apps");
  CHECK(std::get<KeyForm>(at<IconButton>(keys, 0U).press).code == 284U);
  CHECK(std::get<KeyForm>(at<IconButton>(keys, 1U).press).code == 84U);
  CHECK(std::get<KeyForm>(at<IconButton>(keys, 2U).press).code == 4U);

  // The steering wheel card: eight keys in two rows.
  const auto& swhl = at<GridLayout>(column, 1U);
  CHECK(swhl.title == "SWHL");
  CHECK(swhl.rows == 2U);
  CHECK(swhl.cols == 4U);
  REQUIRE(swhl.cells.size() == 8U);
  CHECK(at<IconButton>(swhl, 0U).text == "Call");
  CHECK(shellOf(at<IconButton>(swhl, 0U)) == "cmd car_service inject-key 5");
  CHECK(at<IconButton>(swhl, 4U).text == "Vol+");
  CHECK(shellOf(at<IconButton>(swhl, 4U)) == "cmd car_service inject-key 24");
  CHECK(shellOf(at<IconButton>(swhl, 7U)) == "cmd car_service inject-key 164");
}

// The navigation plugin that ships: Back, Home and Recent apps, as keys that
// go down on press and up on release.
TEST_CASE("The navigation plugin loads, with its three keys in a row") {
  const PluginHost host({std::filesystem::path(IV_ASSET_DIR) / "plugins"});
  const uint32_t slot = slotOf(host, "navigation");
  const LuaPlugin& plugin = *host.plugins()[slot];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().name == "Navigation");
  // The folders are read in sorted order: after the AAOS plugin, before the
  // pointer plugin.
  CHECK(slotOf(host, "aaos") < slot);
  CHECK(slot < slotOf(host, "pointer"));

  const auto& column = std::get<GridLayout>(plugin.root().node);
  REQUIRE(column.cells.size() == 1U);
  const auto& keys = at<GridLayout>(column, 0U);
  CHECK(keys.title.empty());
  CHECK(keys.rows == 1U);
  CHECK(keys.cols == 3U);
  REQUIRE(keys.cells.size() == 3U);
  const struct {
    const char* text;
    const char* icon;
    uint32_t code;
  } expected[] = {{"Back", "chevron-left", 4U},
                  {"Home", "circle", 3U},
                  {"Recents", "square", 187U}};
  for (size_t index = 0U; index < keys.cells.size(); ++index) {
    const auto& button = at<IconButton>(keys, index);
    CHECK(button.text == expected[index].text);
    CHECK(button.icon == IconNames::glyphOf(expected[index].icon));
    const auto* const key = std::get_if<KeyForm>(&button.press);
    REQUIRE(key != nullptr);
    CHECK(key->code == expected[index].code);
  }
}

// The example in the docs, which does not ship, must still load.
TEST_CASE("The vendor-bytes example loads, with six buttons that write bytes") {
  const std::filesystem::path examples =
      std::filesystem::path(IV_ASSET_DIR).parent_path() / "docs" / "features" /
      "plugins" / "examples";
  const PluginHost host({examples});
  REQUIRE(host.plugins().size() == 1U);
  const LuaPlugin& plugin = *host.plugins()[0];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().id == "vendor-bytes");
  const auto& column = std::get<GridLayout>(plugin.root().node);
  REQUIRE(column.cells.size() == 1U);
  const auto& wheel = at<GridLayout>(column, 0U);
  REQUIRE(wheel.cells.size() == 6U);
  const auto& call = at<IconButton>(wheel, 0U);
  CHECK(std::holds_alternative<FunctionRef>(call.press));
  CHECK(std::holds_alternative<FunctionRef>(call.release));
}

// The example of API 2: Hold 3 s picks a point, then holds a finger on it.
TEST_CASE("The touch-lab example holds a finger on the point picked") {
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({examplesOfApi2()}, limits);
  const uint32_t slot = slotOf(host, "touch-lab");
  LuaPlugin& plugin = *host.plugins()[slot];
  REQUIRE_FALSE(plugin.error().has_value());
  RecordingDevice device;
  const TickInput input{.ready = true, .display = {1000U, 2000U}};
  host.tick(device, input);
  pressAt(plugin, 0U, device);
  REQUIRE(host.scene().capture().has_value());
  CHECK(host.pointer({POINTER_KIND_PRESS, 499.5F, 999.5F, 0.0F}, 4.0F, device));
  CHECK(
      host.pointer({POINTER_KIND_RELEASE, 499.5F, 999.5F, 0.0F}, 4.0F, device));
  host.tick(device, input);
  // The finger is 1 of the plugin's slot.
  const uint64_t pointer = uint64_t{slot} * FINGER_COUNT + 1U;
  CHECK(device.calls == std::vector<std::string>{
                            std::format("touch down 0.50 0.50 {}", pointer)});
  CHECK(host.scene().drawing(slot).shapes.size() == 1U);
  *now += std::chrono::milliseconds(3000);
  host.tick(device, input);
  CHECK(device.calls.back() == std::format("touch up 0.50 0.50 {}", pointer));
  CHECK(host.scene().drawing(slot).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
}

// The example of streams and assets: Push copies its file, then reads it back;
// Read shows it; Touches runs getevent.
TEST_CASE("The device-lab example pushes and reads its asset") {
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({examplesOfApi2()}, limits);
  LuaPlugin& plugin = *host.plugins()[slotOf(host, "device-lab")];
  REQUIRE_FALSE(plugin.error().has_value());
  RecordingDevice device;
  const TickInput input{.ready = true, .display = {1000U, 2000U}};
  host.tick(device, input);

  pressAt(plugin, 1U, device);
  REQUIRE(device.jobs.size() == 1U);
  CHECK(device.jobs[0]->bytes == "Hello from the device lab plugin.\n");
  CHECK(device.jobs[0]->path == "/data/local/tmp/iv-hello.txt");
  CHECK(device.jobs[0]->mode == 0644U);
  device.jobs[0]->end(JOB_STATUS_OK);
  host.tick(device, input);
  CHECK(device.calls.back() == "exec cat /data/local/tmp/iv-hello.txt");

  pressAt(plugin, 2U, device);
  pressAt(plugin, 0U, device);
  host.tick(device, input);  // its task starts
  CHECK(device.calls.back() == "spawn getevent -lt");
  CHECK_FALSE(plugin.error().has_value());
}

// The pointer plugin that ships: Point and Region leave their shapes on the
// overlay, and Clear takes them out.
TEST_CASE("The pointer plugin marks a point and a region, and clears them") {
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({std::filesystem::path(IV_ASSET_DIR) / "plugins"}, limits);
  const uint32_t slot = slotOf(host, "pointer");
  LuaPlugin& plugin = *host.plugins()[slot];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().name == "Pointer");
  RecordingDevice device;
  const TickInput input{.ready = true, .display = {1000U, 2000U}};
  host.tick(device, input);

  // A press that goes to the device: the plugin watches it.
  CHECK_FALSE(
      host.pointer({POINTER_KIND_PRESS, 10.0F, 20.0F, 0.0F}, 4.0F, device));
  CHECK_FALSE(
      host.pointer({POINTER_KIND_RELEASE, 10.0F, 20.0F, 0.0F}, 4.0F, device));
  auto texts = cardTexts(plugin, device);
  REQUIRE(texts.size() == 4U);
  CHECK(texts[0].starts_with("Mouse: "));
  CHECK(texts[1] == "Press: 10, 20");
  CHECK(texts[2] == "Picked: -");
  CHECK(texts[3] == "Display: 1000 x 2000");

  // Point picks points until its task is cancelled, as a second press of the
  // button does.
  const std::optional<uint64_t> points = pressAt(plugin, 1U, device);
  REQUIRE(points.has_value());
  const auto click = [&](const float i_x, const float i_y) {
    REQUIRE(host.scene().capture().has_value());
    CHECK(host.pointer({POINTER_KIND_PRESS, i_x, i_y, 0.0F}, 4.0F, device));
    CHECK(host.pointer({POINTER_KIND_RELEASE, i_x, i_y, 0.0F}, 4.0F, device));
    host.tick(device, input);
  };
  click(250.0F, 500.0F);
  CHECK(host.scene().drawing(slot).shapes.size() == 2U);  // a ring, its text
  CHECK(cardTexts(plugin, device)[2] == "Point: 250, 500");
  click(600.0F, 700.0F);
  CHECK(host.scene().drawing(slot).shapes.size() == 4U);
  CHECK(cardTexts(plugin, device)[2] == "Point: 600, 700");
  CHECK(plugin.runs(*points));
  plugin.cancel(*points, device);
  CHECK_FALSE(plugin.runs(*points));
  CHECK_FALSE(host.scene().capture().has_value());

  // Region selects regions until Esc.
  const std::optional<uint64_t> regions = pressAt(plugin, 0U, device);
  REQUIRE(regions.has_value());
  CHECK(host.pointer({POINTER_KIND_PRESS, 100.0F, 100.0F, 0.0F}, 4.0F, device));
  CHECK(host.pointer({POINTER_KIND_MOVE, 300.0F, 400.0F, 0.0F}, 4.0F, device));
  CHECK(
      host.pointer({POINTER_KIND_RELEASE, 300.0F, 400.0F, 0.0F}, 4.0F, device));
  host.tick(device, input);
  CHECK(host.scene().drawing(slot).shapes.size() == 6U);
  CHECK(cardTexts(plugin, device)[2] == "Region: 100, 100, 200 x 300");
  REQUIRE(host.scene().capture().has_value());     // the next region
  host.scene().endCapture(CAPTURE_END_CANCELLED);  // Esc
  host.tick(device, input);
  CHECK_FALSE(plugin.runs(*regions));
  CHECK(cardTexts(plugin, device)[2] == "Region: cancelled");

  pressAt(plugin, 2U, device);  // Clear
  CHECK(host.scene().drawing(slot).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
  // No touch went to the device from the plugin.
  CHECK(device.calls.empty());
}

// A second press of Hold 3 s cancels its task: the finger goes up at once.
TEST_CASE("The touch-lab example lifts its finger when the hold is cancelled") {
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({examplesOfApi2()}, limits);
  const uint32_t slot = slotOf(host, "touch-lab");
  LuaPlugin& plugin = *host.plugins()[slot];
  RecordingDevice device;
  const TickInput input{.ready = true, .display = {1000U, 2000U}};
  host.tick(device, input);
  const std::optional<uint64_t> hold = pressAt(plugin, 0U, device);
  REQUIRE(hold.has_value());
  CHECK(host.pointer({POINTER_KIND_PRESS, 499.5F, 999.5F, 0.0F}, 4.0F, device));
  CHECK(
      host.pointer({POINTER_KIND_RELEASE, 499.5F, 999.5F, 0.0F}, 4.0F, device));
  host.tick(device, input);
  const uint64_t pointer = uint64_t{slot} * FINGER_COUNT + 1U;
  CHECK(device.calls.back() == std::format("touch down 0.50 0.50 {}", pointer));
  plugin.cancel(*hold, device);
  CHECK(device.calls.back() == std::format("touch up 0.50 0.50 {}", pointer));
  CHECK(host.scene().drawing(slot).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
}

}  // namespace iv::plugin
