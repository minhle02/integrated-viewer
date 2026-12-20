// The AAOS plugin that ships with the app, loaded from the assets folder.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <string>
#include <variant>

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

}  // namespace iv::plugin
