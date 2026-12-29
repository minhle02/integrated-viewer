// The plugins that ship with the app, from the assets folder, and the examples
// of the docs.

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
#include "support/Required.h"

namespace iv::plugin {
namespace {

template <class Node>
const Node& at(const GridLayout& i_grid, const size_t i_index) {
  REQUIRE(i_grid.cells.at(i_index) != nullptr);
  return std::get<Node>(i_grid.cells.at(i_index)->node);
}

// Calls onPressed, and onReleased if there is one.
void click(LuaPlugin& o_plugin, const Action& i_action,
           const CallArgs& i_args = {}) {
  o_plugin.call(testsupport::Required::of(i_action.pressed), i_args,
                MIRROR_SLOT_FIRST);
  if (i_action.released) {
    o_plugin.call(*i_action.released, i_args, MIRROR_SLOT_FIRST);
  }
}

// The place of the plugin with the name in the host: its number.
uint32_t indexOf(const PluginHost& i_host, const std::string& i_name) {
  const auto plugins = i_host.plugins();
  uint32_t index = 0U;
  while (index < plugins.size() && plugins[index]->manifest().name != i_name) {
    ++index;
  }
  INFO("no plugin " << i_name);
  REQUIRE(index < plugins.size());
  return index;
}

std::filesystem::path shipped() {
  return std::filesystem::path(IV_ASSET_DIR) / "plugins";
}

std::filesystem::path examples() {
  return std::filesystem::path(IV_ASSET_DIR).parent_path() / "docs" /
         "features" / "plugin-platform" / "examples";
}

// The examples of the plugin kit.
std::filesystem::path kitExamples() {
  return std::filesystem::path(IV_ASSET_DIR).parent_path() / "sdk" / "lua" /
         "examples";
}

// A host with the channels of the device, after its first tick: the cards of
// the first mirror run.
void start(PluginHost& o_host, RecordingDevice& o_device) {
  o_host.setAdbDeviceChannel(&o_device.adb());
  o_host.setScrcpyChannel(MIRROR_SLOT_FIRST,
                          &o_device.scrcpy(MIRROR_SLOT_FIRST));
  o_host.setScrcpyChannel(MIRROR_SLOT_SECOND,
                          &o_device.scrcpy(MIRROR_SLOT_SECOND));
  o_host.tick();
}

// The column of the plugin's card on the first mirror.
const GridLayout& columnOf(const LuaPlugin& i_plugin,
                           const MirrorSlot i_slot = MIRROR_SLOT_FIRST) {
  const Component* const tree = i_plugin.cardTree(i_slot);
  REQUIRE(tree != nullptr);
  return std::get<GridLayout>(tree->node);
}

// Gives the task of the press, if it did not end at once.
std::optional<uint64_t> pressAt(LuaPlugin& o_plugin, const size_t i_index) {
  const auto& tools = at<GridLayout>(columnOf(o_plugin), 0U);
  return o_plugin.call(
      testsupport::Required::of(at<IconButton>(tools, i_index).action.pressed),
      CallArgs{}, MIRROR_SLOT_FIRST);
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
std::vector<std::string> cardTexts(
    LuaPlugin& o_plugin, const MirrorSlot i_slot = MIRROR_SLOT_FIRST) {
  const auto& column = columnOf(o_plugin, i_slot);
  const size_t last = column.cells.size() - 1U;
  TextCanvas canvas;
  o_plugin.drawCustom(std::get<Custom>(column.cells.at(last)->node), canvas,
                      i_slot);
  return canvas.texts;
}

}  // namespace

TEST_CASE("The AAOS plugin loads, with the parts of its two cards") {
  RecordingDevice device;  // outlives the host
  PluginHost host({shipped()});
  start(host, device);
  LuaPlugin& plugin = *host.plugins()[indexOf(host, "aaos")];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().title == "AAOS controls");

  const auto& column = columnOf(plugin);
  REQUIRE(column.cells.size() == 2U);

  // The knob card: the rotary, and three keys under it.
  const auto& ccp = at<GridLayout>(column, 0U);
  CHECK(ccp.title == "CCP KNOB");
  const auto& knob = at<RotaryControl>(ccp, 0U);
  CHECK(knob.nudges == 8U);
  click(plugin, knob.actions.center);
  click(plugin, knob.actions.clockwise);
  click(plugin, knob.actions.counterClockwise);
  click(plugin, knob.actions.nudgeAll,
        {CALL_KIND_DIRECTION, DIRECTION_UP_LEFT});
  CHECK(device.calls ==
        std::vector<std::string>{"shell cmd car_service inject-key 23",
                                 "shell cmd car_service inject-rotary -c true",
                                 "shell cmd car_service inject-rotary -c false",
                                 "shell cmd car_service inject-key 268"});
  const auto& keys = at<GridLayout>(ccp, 1U);
  REQUIRE(keys.cells.size() == 3U);
  CHECK(at<IconButton>(keys, 0U).text == "Apps");
  device.calls.clear();
  for (size_t cell = 0U; cell < 3U; ++cell) {
    click(plugin, at<IconButton>(keys, cell).action);
  }
  CHECK(device.calls == std::vector<std::string>{"key down 284", "key up 284",
                                                 "key down 84", "key up 84",
                                                 "key down 4", "key up 4"});

  // The steering wheel card: eight keys in two rows.
  const auto& swhl = at<GridLayout>(column, 1U);
  CHECK(swhl.title == "SWHL");
  CHECK(swhl.rows == 2U);
  CHECK(swhl.cols == 4U);
  REQUIRE(swhl.cells.size() == 8U);
  CHECK(at<IconButton>(swhl, 0U).text == "Call");
  CHECK(at<IconButton>(swhl, 4U).text == "Vol+");
  device.calls.clear();
  for (const size_t cell : {0U, 4U, 7U}) {
    click(plugin, at<IconButton>(swhl, cell).action);
  }
  CHECK(device.calls ==
        std::vector<std::string>{"shell cmd car_service inject-key 5",
                                 "shell cmd car_service inject-key 24",
                                 "shell cmd car_service inject-key 164"});
}

// The navigation plugin that ships: Back, Home and Recent apps, as keys that
// go down on press and up on release.
TEST_CASE("The navigation plugin loads, with its three keys in a row") {
  RecordingDevice device;  // outlives the host
  PluginHost host({shipped()});
  start(host, device);
  const uint32_t index = indexOf(host, "navigation");
  LuaPlugin& plugin = *host.plugins()[index];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().title == "Navigation");
  // The folders are read in sorted order: after the AAOS plugin, before the
  // pointer plugin.
  CHECK(indexOf(host, "aaos") < index);
  CHECK(index < indexOf(host, "pointer"));

  const auto& column = columnOf(plugin);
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
  for (size_t cell = 0U; cell < keys.cells.size(); ++cell) {
    const auto& button = at<IconButton>(keys, cell);
    CHECK(button.text == expected[cell].text);
    CHECK(button.icon == IconNames::glyphOf(expected[cell].icon));
    device.calls.clear();
    click(plugin, button.action);
    CHECK(device.calls == std::vector<std::string>{
                              std::format("key down {}", expected[cell].code),
                              std::format("key up {}", expected[cell].code)});
  }
}

// The example in the docs, which does not ship, must still load.
TEST_CASE("The vendor-bytes example loads, with six buttons that write bytes") {
  RecordingDevice device;  // outlives the host
  PluginHost host({examples()});
  start(host, device);
  LuaPlugin& plugin = *host.plugins()[indexOf(host, "vendor-bytes")];
  REQUIRE_FALSE(plugin.error().has_value());
  const auto& column = columnOf(plugin);
  REQUIRE(column.cells.size() == 1U);
  const auto& wheel = at<GridLayout>(column, 0U);
  REQUIRE(wheel.cells.size() == 6U);
  const auto& call = at<IconButton>(wheel, 0U);
  CHECK(call.action.released.has_value());
  plugin.call(testsupport::Required::of(call.action.pressed), {},
              MIRROR_SLOT_FIRST);
  CHECK(device.calls ==
        std::vector<std::string>{
            "shell printf '\\001\\001' > /dev/vcs_simulator_rx"});
}

// The touch-lab example: Hold 3 s picks a point, then holds a finger on it.
TEST_CASE("The touch-lab example holds a finger on the point picked") {
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({examples()}, limits);
  const uint32_t index = indexOf(host, "touch-lab");
  LuaPlugin& plugin = *host.plugins()[index];
  REQUIRE_FALSE(plugin.error().has_value());
  start(host, device);
  pressAt(plugin, 0U);
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_PRESS, 500.0F, 1000.0F, 0.0F}, 4.0F));
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_RELEASE, 500.0F, 1000.0F, 0.0F}, 4.0F));
  host.tick();
  // The finger is 1 of the plugin's number.
  const uint64_t pointer = uint64_t{index} * FINGER_COUNT + 1U;
  CHECK(device.calls == std::vector<std::string>{
                            std::format("touch down 500 1000 {}", pointer)});
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.size() == 1U);
  *now += std::chrono::milliseconds(3000);
  host.tick();
  CHECK(device.calls.back() == std::format("touch up 500 1000 {}", pointer));
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
}

// The example of streams and assets: Push copies its file, then reads it back;
// Read shows it; Touches runs getevent.
TEST_CASE("The device-lab example pushes and reads its asset") {
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({examples()}, limits);
  LuaPlugin& plugin = *host.plugins()[indexOf(host, "device-lab")];
  REQUIRE_FALSE(plugin.error().has_value());
  start(host, device);

  pressAt(plugin, 1U);
  REQUIRE(device.jobs.size() == 1U);
  CHECK(device.jobs[0]->bytes == "Hello from the device lab plugin.\n");
  CHECK(device.jobs[0]->path == "/data/local/tmp/iv-hello.txt");
  CHECK(device.jobs[0]->mode == 0644U);
  device.jobs[0]->end(JOB_STATUS_OK);
  host.tick();
  CHECK(device.calls.back() == "exec cat /data/local/tmp/iv-hello.txt");

  pressAt(plugin, 2U);
  pressAt(plugin, 0U);
  host.tick();  // its task starts
  CHECK(device.calls.back() == "spawn getevent -lt");
  CHECK_FALSE(plugin.error().has_value());
}

// The example of helpers: a rail page, with or without the helpers of the
// window.
TEST_CASE("The helper-lab example loads, with its page") {
  const PluginHost host({examples()});
  const LuaPlugin& plugin = *host.plugins()[indexOf(host, "helper-lab")];
  REQUIRE_FALSE(plugin.error().has_value());
  REQUIRE(plugin.registry().railPages.size() == 1U);
  CHECK(plugin.registry().railPages[0].title == "Helpers");
}

// The pointer plugin that ships: Point and Region leave their shapes on the
// overlay, and Clear takes them out.
TEST_CASE("The pointer plugin marks a point and a region, and clears them") {
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({shipped()}, limits);
  const uint32_t index = indexOf(host, "pointer");
  LuaPlugin& plugin = *host.plugins()[index];
  REQUIRE_FALSE(plugin.error().has_value());
  CHECK(plugin.manifest().title == "Pointer");
  start(host, device);

  // A press that goes to the device: the plugin watches it.
  CHECK_FALSE(host.pointer(MIRROR_SLOT_FIRST,
                           {POINTER_KIND_PRESS, 10.0F, 20.0F, 0.0F}, 4.0F));
  CHECK_FALSE(host.pointer(MIRROR_SLOT_FIRST,
                           {POINTER_KIND_RELEASE, 10.0F, 20.0F, 0.0F}, 4.0F));
  auto texts = cardTexts(plugin);
  REQUIRE(texts.size() == 4U);
  CHECK(texts[0].starts_with("Mouse: "));
  CHECK(texts[1] == "Press: 10, 20");
  CHECK(texts[2] == "Picked: -");
  CHECK(texts[3] == "Display: 1000 x 2000");

  // Point picks points until its task is cancelled, as a second press of the
  // button does.
  const std::optional<uint64_t> points = pressAt(plugin, 1U);
  REQUIRE(points.has_value());
  const auto click = [&](const float i_x, const float i_y) {
    REQUIRE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());
    CHECK(host.pointer(MIRROR_SLOT_FIRST, {POINTER_KIND_PRESS, i_x, i_y, 0.0F},
                       4.0F));
    CHECK(host.pointer(MIRROR_SLOT_FIRST,
                       {POINTER_KIND_RELEASE, i_x, i_y, 0.0F}, 4.0F));
    host.tick();
  };
  click(250.0F, 500.0F);
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.size() ==
        2U);  // a ring, its text
  CHECK(cardTexts(plugin)[2] == "Point: 250, 500");
  click(600.0F, 700.0F);
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.size() == 4U);
  CHECK(cardTexts(plugin)[2] == "Point: 600, 700");
  CHECK(plugin.runs(testsupport::Required::of(points)));
  plugin.cancel(testsupport::Required::of(points));
  CHECK_FALSE(plugin.runs(testsupport::Required::of(points)));
  CHECK_FALSE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());

  // Region selects regions until Esc.
  const std::optional<uint64_t> regions = pressAt(plugin, 0U);
  REQUIRE(regions.has_value());
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_PRESS, 100.0F, 100.0F, 0.0F}, 4.0F));
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_MOVE, 300.0F, 400.0F, 0.0F}, 4.0F));
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_RELEASE, 300.0F, 400.0F, 0.0F}, 4.0F));
  host.tick();
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.size() == 6U);
  CHECK(cardTexts(plugin)[2] == "Region: 100, 100, 200 x 300");
  REQUIRE(
      host.scene(MIRROR_SLOT_FIRST).capture().has_value());  // the next region
  host.scene(MIRROR_SLOT_FIRST).endCapture(CAPTURE_END_CANCELLED);  // Esc
  host.tick();
  CHECK_FALSE(plugin.runs(testsupport::Required::of(regions)));
  CHECK(cardTexts(plugin)[2] == "Region: cancelled");

  pressAt(plugin, 2U);  // Clear
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
  // No touch went to the device from the plugin.
  CHECK(device.calls.empty());
}

// A second press of Hold 3 s cancels its task: the finger goes up at once.
TEST_CASE("The touch-lab example lifts its finger when the hold is cancelled") {
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({examples()}, limits);
  const uint32_t index = indexOf(host, "touch-lab");
  LuaPlugin& plugin = *host.plugins()[index];
  start(host, device);
  const std::optional<uint64_t> hold = pressAt(plugin, 0U);
  REQUIRE(hold.has_value());
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_PRESS, 500.0F, 1000.0F, 0.0F}, 4.0F));
  CHECK(host.pointer(MIRROR_SLOT_FIRST,
                     {POINTER_KIND_RELEASE, 500.0F, 1000.0F, 0.0F}, 4.0F));
  host.tick();
  const uint64_t pointer = uint64_t{index} * FINGER_COUNT + 1U;
  CHECK(device.calls.back() == std::format("touch down 500 1000 {}", pointer));
  plugin.cancel(testsupport::Required::of(hold));
  CHECK(device.calls.back() == std::format("touch up 500 1000 {}", pointer));
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(index).shapes.empty());
  CHECK_FALSE(plugin.error().has_value());
}

// Each plugin that ships loads, and those with a card have one on each mirror.
// Pointer has its tools on each, for the overlay of that mirror.
TEST_CASE("The plugins that ship have a card on each mirror") {
  RecordingDevice device;  // outlives the host
  device.secondReady = true;
  PluginHost host({shipped()});
  start(host, device);
  for (const auto& plugin : host.plugins()) {
    INFO(plugin->manifest().name);
    REQUIRE_FALSE(plugin->error().has_value());
    // The PID finder works on the log.
    CHECK(plugin->hasCard() == (plugin->manifest().name != "pid-finder"));
    if (plugin->hasCard()) {
      CHECK(plugin->cardTree(MIRROR_SLOT_FIRST) != nullptr);
      CHECK(plugin->cardTree(MIRROR_SLOT_SECOND) != nullptr);
    }
  }
  const LuaPlugin& pointer = *host.plugins()[indexOf(host, "pointer")];
  CHECK(columnOf(pointer, MIRROR_SLOT_FIRST).cells.size() == 2U);
  CHECK(columnOf(pointer, MIRROR_SLOT_SECOND).cells.size() == 2U);
}

// The kit gives these to authors: each one loads, and the card builds.
TEST_CASE("The examples of the plugin kit load with no error") {
  RecordingDevice device;  // outlives the host
  PluginHost host({kitExamples()});
  start(host, device);
  for (const char* const name :
       {"app-manager", "card-example", "helper-example", "search-groups",
        "tag-suggestions"}) {
    INFO(name);
    CHECK_FALSE(host.plugins()[indexOf(host, name)]->error().has_value());
  }
}

// The examples of rail pages: their pages build with no error.
TEST_CASE("The page examples build their pages") {
  RecordingDevice device;  // outlives the host
  PluginHost host({examples(), kitExamples()});
  start(host, device);
  // The name, the page, and the components at the top of the page.
  struct Example {
    const char* name;
    const char* page;
    size_t top;
  };
  for (const auto& [name, page, top] : {Example{"components-lab", "lab", 5U},
                                        Example{"app-manager", "apps", 3U}}) {
    INFO(name);
    LuaPlugin& plugin = *host.plugins()[indexOf(host, name)];
    REQUIRE_FALSE(plugin.error().has_value());
    REQUIRE(plugin.registry().railPages.size() == 1U);
    plugin.showPage(page);
    host.tick();
    host.tick();
    CHECK_FALSE(plugin.error().has_value());
    const Component* const tree = plugin.pageTree(page);
    REQUIRE(tree != nullptr);
    CHECK(tree->children.size() == top);
  }
}

}  // namespace iv::plugin
