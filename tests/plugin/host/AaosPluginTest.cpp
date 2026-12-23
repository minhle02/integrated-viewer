// The AAOS plugin that ships with the app, loaded from the assets folder.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <filesystem>
#include <string>
#include <variant>

#include "PluginTestSupport.h"
#include "iv/plugin/core/Component.h"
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
  for (uint32_t slot = 0U; slot < plugins.size(); ++slot) {
    if (plugins[slot]->manifest().id == i_id) {
      return slot;
    }
  }
  FAIL("no plugin " << i_id);
  return 0U;
}

std::filesystem::path examplesOfApi2() {
  return std::filesystem::path(IV_ASSET_DIR).parent_path() / "docs" /
         "features" / "plugins-v2" / "examples";
}

void pressAt(LuaPlugin& o_plugin, const size_t i_index,
             PluginDevice& o_device) {
  const auto& column = std::get<GridLayout>(o_plugin.root().node);
  const auto& tools = at<GridLayout>(column, 0U);
  o_plugin.call(std::get<FunctionRef>(at<IconButton>(tools, i_index).press),
                o_device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
}

}  // namespace

TEST_CASE("The AAOS plugin loads, with the parts of its two cards") {
  const PluginHost host({std::filesystem::path(IV_ASSET_DIR) / "plugins"});
  REQUIRE(host.plugins().size() == 1U);
  const LuaPlugin& plugin = *host.plugins()[0];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().id == "aaos");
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

}  // namespace iv::plugin
