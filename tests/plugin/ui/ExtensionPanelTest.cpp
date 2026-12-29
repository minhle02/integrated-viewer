// The extension panel drawn by Dear ImGui without a window, with the fonts of
// the desktop app, over a full-window "picture" that takes the mouse as the
// mirror's screen does, and given mouse events.

#include <imgui.h>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/platform/MappedFile.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/Layout.h"
#include "iv/plugin/core/SliderGeometry.h"
#include "iv/plugin/ui/ExtensionPanel.h"
#include "iv/plugin/ui/PanelMetrics.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::plugin {
namespace {

using Catch::Approx;

constexpr float WIDTH = 1000.0F;
constexpr float HEIGHT = 700.0F;
// The area of the picture: below a bar of 40.
constexpr Rect BOUNDS{0.0F, 40.0F, WIDTH, HEIGHT - 40.0F};

class FontFiles {
 public:
  FontFiles() {
    const std::filesystem::path folder =
        std::filesystem::path(IV_ASSET_DIR) / "fonts";
    for (const char* const name : {"Inter-Regular.ttf", "Inter-SemiBold.ttf",
                                   "JetBrainsMono-Regular.ttf",
                                   "JetBrainsMono-Bold.ttf", "lucide.ttf"}) {
      auto file = platform::MappedFile::open(folder / name);
      REQUIRE(file.has_value());
      m_files.push_back(std::move(*file));
    }
  }

  ui::FontData data() const {
    return {m_files[0]->bytes(),
            m_files[1]->bytes(),
            m_files[2]->bytes(),
            m_files[3]->bytes(),
            m_files[4]->bytes(),
            {},
            {}};
  }

 private:
  std::vector<std::unique_ptr<platform::MappedFile>> m_files;
};

// The plugins of a test: name and the body of build(card, scrcpyChannel). The
// manifest and the card are made for each.
using Scripts = std::vector<std::pair<std::string, std::string>>;

const char* const KEYS_AND_KNOB = R"(
  local function shell(command)
    return { onPressed = function() adbDeviceChannel.shell(command) end }
  end
  card:add(ui.IconButton{ icon = "volume-2", text = "Vol+",
    onPressed = function() scrcpyChannel.key("VOLUME_UP", "down") end,
    onReleased = function() scrcpyChannel.key("VOLUME_UP", "up") end })
  card:add(ui.IconButton{ icon = "search", text = "Go",
    onPressed = shell("echo go").onPressed })
  card:add(ui.RotaryControl{
    nudges = 8, size = 160,
    center = {
      onPressed = function() scrcpyChannel.key("DPAD_CENTER", "down") end,
      onReleased = function() scrcpyChannel.key("DPAD_CENTER", "up") end },
    rotate = { cw = shell("cw"), ccw = shell("ccw") },
    nudge = {
      onPressed = function(direction)
        adbDeviceChannel.shell(direction .. " down")
      end,
      onReleased = function(direction)
        adbDeviceChannel.shell(direction .. " up")
      end } })
)";

class Harness {
 public:
  explicit Harness(const Scripts& i_scripts, PanelChoice i_choice = {}) {
    for (const auto& [name, body] : i_scripts) {
      m_folder.write(name + "/plugin.toml",
                     std::format("name = \"{0}\"\ntitle = \"Plugin {0}\"\n"
                                 "entry_point = \"panel.lua\"\n"
                                 "files = [\"panel.lua\"]\n",
                                 name));
      // A line of the body is one more in panel.lua.
      m_folder.write(name + "/panel.lua",
                     "plugin.registerMirrorPluginCard{ build = function(card, "
                     "scrcpyChannel)\n" +
                         body + "\nend }\n");
    }
    m_host = std::make_unique<PluginHost>(
        std::vector<std::filesystem::path>{m_folder.path()});
    m_host->setAdbDeviceChannel(&device.adb());
    m_host->setScrcpyChannel(MIRROR_SLOT_FIRST,
                             &device.scrcpy(MIRROR_SLOT_FIRST));
    m_host->setScrcpyChannel(MIRROR_SLOT_SECOND,
                             &device.scrcpy(MIRROR_SLOT_SECOND));
    m_panel = std::make_unique<ExtensionPanel>(
        *m_host, MIRROR_SLOT_FIRST, std::move(i_choice),
        [this](const PanelChoice& i_choice) { choices.push_back(i_choice); });
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load(m_fontFiles.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    frames(3U);
  }
  Harness(const Harness&) = delete;
  Harness& operator=(const Harness&) = delete;
  ~Harness() {
    m_second.reset();
    m_panel.reset();
    m_host.reset();  // before the device, which its plugins may still call
    ImGui::DestroyContext();
  }

  // The panel of the second mirror of the integrated app, in i_bounds. That
  // mirror runs from now.
  void addSecond(const Rect& i_bounds) {
    m_secondBounds = i_bounds;
    device.secondReady = true;
    m_second = std::make_unique<ExtensionPanel>(*m_host, MIRROR_SLOT_SECOND,
                                                PanelChoice{}, nullptr);
    frames(3U);
  }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      drawPicture();
      // As the window: the host's tick, then the panel.
      m_host->tick();
      m_panel->draw(BOUNDS, enabled, m_look);
      if (m_second) {
        m_second->draw(m_secondBounds, enabled, m_look);
      }
      ImGui::EndFrame();
    }
  }

  void move(const float i_x, const float i_y) {
    ImGui::GetIO().AddMousePosEvent(i_x, i_y);
    frames(2U);
  }
  void down(const float i_x, const float i_y) {
    move(i_x, i_y);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
  }
  void up() {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U);
  }
  void click(const float i_x, const float i_y) {
    down(i_x, i_y);
    up();
  }

  // The place of a component of the card of the plugin that has the index, in
  // the window as it is now. It is the same sum that the panel does.
  Rect rectOf(const size_t i_plugin, const size_t i_item) const {
    const Rect window = m_panel->windowRect();
    const LuaPlugin& plugin = *m_host->plugins()[i_plugin];
    // Under the strip with the drop-down, in each mode.
    float top = window.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING +
                PANEL_PICK_HEIGHT + PANEL_BODY_PADDING;
    if (!enabled) {
      top += PANEL_HINT_HEIGHT + PANEL_BODY_PADDING;
    }
    for (size_t before = 0U; before < i_plugin; ++before) {
      top +=
          cardHeight(*m_host->plugins()[before], window.width) + PANEL_CARD_GAP;
    }
    const float inner = window.width - 2.0F * PANEL_BODY_PADDING -
                        2.0F * (1.0F + PANEL_CARD_PADDING);
    const Point origin{
        window.x + PANEL_BODY_PADDING + 1.0F + PANEL_CARD_PADDING,
        top + 1.0F + PANEL_CARD_PADDING + PANEL_CARD_TITLE_HEIGHT +
            PANEL_CARD_PADDING};
    return Layout::arrange(treeOf(plugin), origin, inner).items.at(i_item).rect;
  }

  static float cardHeight(const LuaPlugin& i_plugin, const float i_width) {
    const float inner = i_width - 2.0F * PANEL_BODY_PADDING -
                        2.0F * (1.0F + PANEL_CARD_PADDING);
    return 2.0F + 2.0F * PANEL_CARD_PADDING + PANEL_CARD_TITLE_HEIGHT +
           Layout::arrange(treeOf(i_plugin), {}, inner).height;
  }

  // The tree of the plugin's card on the first mirror, which must be there.
  static const Component& treeOf(const LuaPlugin& i_plugin) {
    const Component* const tree = i_plugin.cardTree(MIRROR_SLOT_FIRST);
    REQUIRE(tree != nullptr);
    return *tree;
  }

  Point centerOf(const size_t i_plugin, const size_t i_item) const {
    const Rect rect = rectOf(i_plugin, i_item);
    return {rect.x + rect.width / 2.0F, rect.y + rect.height / 2.0F};
  }

  void clickItem(const size_t i_plugin, const size_t i_item) {
    const Point at = centerOf(i_plugin, i_item);
    click(at.x, at.y);
  }

  // The middle of the button of a mode in the title bar: left of Reload, whose
  // width comes from its text, as the panel has it.
  Point modeButton(const PanelMode i_mode) const {
    const Rect window = m_panel->windowRect();
    const std::string label =
        IconNames::glyphOf("rotate-cw").value_or("") + " Reload";
    const float labelWidth = m_look.fonts.text.font
                                 ->CalcTextSizeA(m_look.fonts.header.size,
                                                 FLT_MAX, 0.0F, label.c_str())
                                 .x;
    const float reloadX =
        window.x + window.width - PANEL_BODY_PADDING - labelWidth - 16.0F;
    const float left = reloadX - 6.0F - 2.0F * PANEL_MODE_BUTTON_WIDTH;
    const float index = i_mode == PANEL_MODE_GRID ? 0.0F : 1.0F;
    return {left + (index + 0.5F) * PANEL_MODE_BUTTON_WIDTH,
            window.y + PANEL_TITLE_HEIGHT / 2.0F};
  }

  // The card of the plugin as it was drawn last, which must be there.
  Rect card(const std::string_view i_id) const {
    const std::optional<Rect> rect = m_panel->cardRect(i_id);
    REQUIRE(rect.has_value());
    return rect.value_or(Rect{});
  }

  void clickMode(const PanelMode i_mode) {
    const Point at = modeButton(i_mode);
    click(at.x, at.y);
  }

  // Makes the window i_width wide, by its right side.
  void widen(const float i_width) {
    const Rect window = m_panel->windowRect();
    const float middle = window.y + window.height / 2.0F;
    down(window.x + window.width - 3.0F, middle);
    move(window.x + i_width - 3.0F, middle);
    up();
  }

  // Clicks the drop-down of the mode, which opens or closes its list.
  void openList() {
    const Rect window = m_panel->windowRect();
    const float top = window.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING;
    click(window.x + PANEL_BODY_PADDING + 40.0F,
          top + PANEL_PICK_HEIGHT / 2.0F);
  }

  // Clicks the option that has the index, in the open list.
  void clickOption(const size_t i_index) {
    const Rect window = m_panel->windowRect();
    const float top = window.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING;
    // The list is 2 under the button, with 4 above its first row of 24.
    click(window.x + PANEL_BODY_PADDING + 40.0F,
          top + PANEL_PICK_HEIGHT + 2.0F + 4.0F +
              (static_cast<float>(i_index) + 0.5F) * PANEL_PICK_HEIGHT);
  }

  // Single: opens the drop-down and clicks the option that has the index.
  void pick(const size_t i_index) {
    openList();
    clickOption(i_index);
  }

  LuaPlugin& plugin(const size_t i_index) {
    return *m_host->plugins()[i_index];
  }
  PluginHost& host() { return *m_host; }
  ExtensionPanel& panel() { return *m_panel; }
  ExtensionPanel& second() { return *m_second; }
  const ui::Look& look() const { return m_look; }

  // The channels of the window. The first mirror runs.
  RecordingDevice device;
  // What the panel is told: a mirror runs.
  bool enabled = true;
  // Each choice that the panel told.
  std::vector<PanelChoice> choices;
  // What the picture under the panel got.
  uint32_t pictureActivated = 0U;
  bool pictureFocused = false;
  bool pictureHovered = false;

 private:
  // As the mirror's screen: one item over the whole area, that is focused by a
  // click.
  void drawPicture() {
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
    const auto flags = static_cast<ImGuiWindowFlags>(
        static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoBringToFrontOnFocus));
    ImGui::Begin("picture", nullptr, flags);
    ImGui::InvisibleButton("screen", ImVec2(WIDTH, HEIGHT));
    if (ImGui::IsItemActivated()) {
      ++pictureActivated;
    }
    pictureFocused = ImGui::IsItemFocused();
    pictureHovered = ImGui::IsItemHovered();
    ImGui::End();
  }

  TempFolder m_folder;
  FontFiles m_fontFiles;
  ui::Look m_look;
  std::unique_ptr<PluginHost> m_host;
  std::unique_ptr<ExtensionPanel> m_panel;
  std::unique_ptr<ExtensionPanel> m_second;
  Rect m_secondBounds;
};

bool has(const std::vector<std::string>& i_calls, const std::string& i_call) {
  return std::ranges::find(i_calls, i_call) != i_calls.end();
}

}  // namespace

TEST_CASE("ExtensionPanel: the window opens at the top left of the area") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect window = harness.panel().windowRect();
  CHECK(window.x == Approx(PANEL_EDGE));
  CHECK(window.y == Approx(BOUNDS.y + PANEL_EDGE));
  CHECK(window.width == Approx(PANEL_WIDTH));
  // The cards are shorter than the area: the window is as high as they are.
  CHECK(window.height ==
        Approx(PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING + PANEL_PICK_HEIGHT +
               2.0F * PANEL_BODY_PADDING +
               Harness::cardHeight(harness.plugin(0), PANEL_WIDTH)));
}

TEST_CASE(
    "ExtensionPanel: cards taller than the area make a window as high as it") {
  std::string script;
  for (uint32_t index = 0U; index < 8U; ++index) {
    script += "card:add(ui.RotaryControl{ size = 160 })\n";
  }
  Harness harness({{"a", script}});
  const Rect window = harness.panel().windowRect();
  CHECK(window.height == Approx(BOUNDS.height - 2.0F * PANEL_EDGE));
}

TEST_CASE("ExtensionPanel: a key button presses on down and releases on up") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);  // Vol+
  harness.down(at.x, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"key down 24"});
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
}

TEST_CASE("ExtensionPanel: two panels have their own windows") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  harness.addSecond(Rect{WIDTH / 2.0F, BOUNDS.y, WIDTH / 2.0F, BOUNDS.height});
  const Rect first = harness.panel().windowRect();
  const Rect second = harness.second().windowRect();
  CHECK(first.x == Approx(PANEL_EDGE));
  CHECK(second.x == Approx(WIDTH / 2.0F + PANEL_EDGE));

  // Vol+ of each panel goes to the mirror of that panel. A shell goes to the
  // one device.
  const Point at = harness.centerOf(0U, 1U);
  harness.click(at.x, at.y);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
  harness.device.calls.clear();
  harness.click(at.x + second.x - first.x, at.y + second.y - first.y);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"second key down 24", "second key up 24"});
  harness.device.calls.clear();
  const Point go = harness.centerOf(0U, 2U);
  harness.click(go.x + second.x - first.x, go.y + second.y - first.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell echo go"});
}

TEST_CASE(
    "ExtensionPanel: a button is held while the mouse is down, anywhere") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  // The mouse goes off the button and off the window: still held.
  harness.move(900.0F, 600.0F);
  CHECK(harness.device.calls.size() == 1U);
  harness.up();
  CHECK(harness.device.calls.back() == "key up 24");
}

TEST_CASE("ExtensionPanel: a shell button runs its command on press only") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 2U);
  harness.down(at.x, at.y);
  harness.up();
  CHECK(harness.device.calls == std::vector<std::string>{"shell echo go"});
}

TEST_CASE(
    "ExtensionPanel: the center of the knob presses and releases its key") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 3U);
  harness.down(at.x, at.y);
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 23", "key up 23"});
}

TEST_CASE(
    "ExtensionPanel: a click on the left half of the ring turns it back") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 3U);
  harness.click(at.x - 0.45F * 80.0F, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell ccw"});
  harness.device.calls.clear();
  harness.click(at.x + 0.45F * 80.0F, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell cw"});
}

TEST_CASE("ExtensionPanel: a half of the ring is held as a button is") {
  Harness harness({{"a", R"(
    card:add(ui.RotaryControl{ size = 160, rotate = { cw = {
      onPressed = function() adbDeviceChannel.shell("down") end,
      onReleased = function() adbDeviceChannel.shell("up") end } } })
  )"}});
  const Point at = harness.centerOf(0U, 0U);
  harness.down(at.x + 0.45F * 80.0F, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell down"});
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell down", "shell up"});
}

TEST_CASE("ExtensionPanel: the wheel over the knob does nothing") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 3U);
  for (const float offset : {-36.0F, 0.0F, 36.0F, 70.0F}) {
    harness.move(at.x + offset, at.y);
    ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
    harness.frames(2U);
    ImGui::GetIO().AddMouseWheelEvent(0.0F, 2.0F);
    harness.frames(2U);
  }
  CHECK(harness.device.calls.empty());
}

TEST_CASE("ExtensionPanel: a nudge calls its function on press and release") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 3U);
  harness.down(at.x + 70.0F, at.y);  // the right nudge
  CHECK(harness.device.calls == std::vector<std::string>{"shell right down"});
  harness.up();
  CHECK(harness.device.calls.back() == "shell right up");
  harness.device.calls.clear();
  harness.down(at.x - 50.0F, at.y - 50.0F);  // up and left
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell up-left down", "shell up-left up"});
}

TEST_CASE(
    "ExtensionPanel: a press on the panel is not a touch on the picture") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  // First the picture takes a click, and the focus.
  harness.click(800.0F, 400.0F);
  CHECK(harness.pictureActivated == 1U);
  CHECK(harness.pictureFocused);
  const uint32_t before = harness.pictureActivated;
  // Then parts, the title bar and a gap of the card are pressed.
  harness.clickItem(0U, 1U);
  const Rect window = harness.panel().windowRect();
  harness.click(window.x + 100.0F, window.y + 10.0F);
  harness.click(window.x + 12.0F, window.y + 200.0F);
  CHECK(harness.pictureActivated == before);
  // None of it took the focus from the picture.
  CHECK(harness.pictureFocused);
  // The picture still works around the panel.
  harness.click(800.0F, 400.0F);
  CHECK(harness.pictureActivated == before + 1U);
}

TEST_CASE("ExtensionPanel: a part is let go when the panel is not enabled") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  harness.enabled = false;
  harness.frames(2U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
  harness.up();
  CHECK(harness.device.calls.size() == 2U);
}

TEST_CASE(
    "ExtensionPanel: a card waits for its mirror, and lets go of a part") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  harness.device.scrcpyReady = false;
  harness.frames(2U);
  // The mirror is gone: no key goes up to it, and the card has no tree.
  CHECK(harness.device.calls == std::vector<std::string>{"key down 24"});
  CHECK(harness.plugin(0U).cardTree(MIRROR_SLOT_FIRST) == nullptr);
  harness.up();
  // The card stays in the panel, with its note.
  CHECK(harness.panel().cardRect("a").has_value());
  // The mirror starts again: a new card, which works.
  harness.device.scrcpyReady = true;
  harness.frames(2U);
  harness.device.calls.clear();
  harness.clickItem(0U, 1U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
}

TEST_CASE("ExtensionPanel: a part is let go when the window loses the focus") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  ImGui::GetIO().AddFocusEvent(false);
  harness.frames(2U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
}

TEST_CASE("ExtensionPanel: a disabled panel takes the press and does nothing") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  harness.enabled = false;
  harness.frames(2U);
  harness.click(800.0F, 400.0F);
  const uint32_t before = harness.pictureActivated;
  harness.clickItem(0U, 1U);
  harness.clickItem(0U, 3U);
  CHECK(harness.device.calls.empty());
  CHECK(harness.pictureActivated == before);
}

TEST_CASE(
    "ExtensionPanel: Reload lets go of a part and reads the plugins again") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const uint64_t first = harness.host().generation();
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  // The mouse moves to Reload, with the button still down: held until up.
  const Rect window = harness.panel().windowRect();
  harness.move(window.x + window.width - 30.0F, window.y + 15.0F);
  CHECK(harness.host().generation() == first);
  harness.up();
  CHECK(harness.host().generation() == first);
  harness.click(window.x + window.width - 30.0F, window.y + 15.0F);
  CHECK(harness.host().generation() != first);
  // The card is still there and works.
  harness.device.calls.clear();
  harness.clickItem(0U, 1U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
}

TEST_CASE("ExtensionPanel: a plugin that changes under a held part ends it") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  harness.host().reload();
  harness.frames(2U);
  // Only the key goes up: the plugin it came from is gone.
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
}

TEST_CASE(
    "ExtensionPanel: a plugin that fails while a part is held still lets its "
    "key go") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A",
      onPressed = function() scrcpyChannel.key("A", "down") end,
      onReleased = function() error("late") end })
    card:add(ui.IconButton{ icon = "mic", text = "B", onPressed = function()
      error("broken") end })
  )"}});
  const Point at = harness.centerOf(0U, 1U);
  harness.down(at.x, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"key down 29"});
  // The release function fails, and the key still goes up first.
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 29", "key up 29"});
  CHECK(harness.plugin(0U).error().has_value());
}

TEST_CASE("ExtensionPanel: an error in a press turns the card into its error") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "B", onPressed = function()
      error("broken") end })
  )"}});
  harness.clickItem(0U, 1U);
  REQUIRE(harness.plugin(0U).error().has_value());
  harness.frames(3U);
  // The plugin's card is its error: nothing more to press.
  harness.device.calls.clear();
  harness.clickItem(0U, 0U);
  CHECK(harness.device.calls.empty());
}

TEST_CASE(
    "ExtensionPanel: a plugin that failed to load has a card, and the others "
    "work") {
  // The good card is the first: the test cannot know how high an error card is.
  Harness harness(
      {{"a-good", KEYS_AND_KNOB}, {"b-bad", "ui.IconButton{ icon = 'nope' }"}});
  REQUIRE_FALSE(harness.plugin(0U).error().has_value());
  REQUIRE(harness.plugin(1U).error().has_value());
  harness.clickItem(0U, 1U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"key down 24", "key up 24"});
  harness.frames(3U);
}

TEST_CASE(
    "ExtensionPanel: the title bar moves the window, and it stays inside") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect first = harness.panel().windowRect();
  harness.down(first.x + 100.0F, first.y + 10.0F);
  harness.move(first.x + 160.0F, first.y + 70.0F);
  harness.up();
  Rect moved = harness.panel().windowRect();
  CHECK(moved.x == Approx(first.x + 60.0F).margin(1.0));
  CHECK(moved.y == Approx(first.y + 60.0F).margin(1.0));
  CHECK(moved.width == Approx(first.width));
  // Dragged far past the right and the bottom edge: it stops at them.
  harness.down(moved.x + 100.0F, moved.y + 10.0F);
  harness.move(5000.0F, 5000.0F);
  harness.up();
  moved = harness.panel().windowRect();
  CHECK(moved.x + moved.width <= BOUNDS.x + BOUNDS.width + 0.5F);
  CHECK(moved.y + moved.height <= BOUNDS.y + BOUNDS.height + 0.5F);
  // And past the top left.
  harness.down(moved.x + 100.0F, moved.y + 10.0F);
  harness.move(-5000.0F, -5000.0F);
  harness.up();
  moved = harness.panel().windowRect();
  CHECK(moved.x >= BOUNDS.x - 0.5F);
  CHECK(moved.y >= BOUNDS.y - 0.5F);
}

TEST_CASE(
    "ExtensionPanel: the corner resizes the window, to at least 240 by 160") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  Rect window = harness.panel().windowRect();
  harness.down(window.x + window.width - 6.0F, window.y + window.height - 6.0F);
  harness.move(window.x + window.width + 50.0F,
               window.y + window.height - 40.0F);
  harness.up();
  Rect resized = harness.panel().windowRect();
  CHECK(resized.width == Approx(window.width + 56.0F).margin(1.0));
  CHECK(resized.height == Approx(window.height - 34.0F).margin(1.0));
  window = resized;
  harness.down(window.x + window.width - 6.0F, window.y + window.height - 6.0F);
  harness.move(0.0F, 0.0F);
  harness.up();
  resized = harness.panel().windowRect();
  CHECK(resized.width == Approx(PANEL_MIN_WIDTH));
  CHECK(resized.height == Approx(PANEL_MIN_HEIGHT));
}

TEST_CASE("ExtensionPanel: the right side resizes the window") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect window = harness.panel().windowRect();
  harness.down(window.x + window.width - 3.0F, window.y + window.height / 2.0F);
  harness.move(window.x + window.width + 37.0F,
               window.y + window.height / 2.0F + 30.0F);
  harness.up();
  const Rect resized = harness.panel().windowRect();
  CHECK(resized.x == Approx(window.x));
  CHECK(resized.width == Approx(window.width + 40.0F).margin(1.0));
  CHECK(resized.height == Approx(window.height));
}

TEST_CASE(
    "ExtensionPanel: the left side resizes the window, and stops at the "
    "minimum") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect window = harness.panel().windowRect();
  const float middle = window.y + window.height / 2.0F;
  harness.down(window.x + 3.0F, middle);
  harness.move(window.x - 3.0F, middle);
  harness.up();
  Rect resized = harness.panel().windowRect();
  CHECK(resized.x == Approx(window.x - 6.0F).margin(1.0));
  CHECK(resized.x + resized.width == Approx(window.x + window.width));
  // Far to the right: the right side stays, the width stops at the minimum.
  harness.down(resized.x + 3.0F, middle);
  harness.move(resized.x + 400.0F, middle);
  harness.up();
  resized = harness.panel().windowRect();
  CHECK(resized.width == Approx(PANEL_MIN_WIDTH));
  CHECK(resized.x + resized.width == Approx(window.x + window.width));
}

TEST_CASE("ExtensionPanel: the bottom side resizes the window") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect window = harness.panel().windowRect();
  const float middle = window.x + window.width / 2.0F;
  harness.down(middle, window.y + window.height - 3.0F);
  harness.move(middle + 20.0F, window.y + window.height + 7.0F);
  harness.up();
  const Rect resized = harness.panel().windowRect();
  CHECK(resized.width == Approx(window.width));
  CHECK(resized.height == Approx(window.height + 10.0F).margin(1.0));
}

TEST_CASE("ExtensionPanel: the bottom left corner resizes both ways") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect window = harness.panel().windowRect();
  harness.down(window.x + 4.0F, window.y + window.height - 4.0F);
  harness.move(window.x - 2.0F, window.y + window.height + 6.0F);
  harness.up();
  const Rect resized = harness.panel().windowRect();
  CHECK(resized.x == Approx(window.x - 6.0F).margin(1.0));
  CHECK(resized.width == Approx(window.width + 6.0F).margin(1.0));
  CHECK(resized.height == Approx(window.height + 10.0F).margin(1.0));
}

TEST_CASE("ExtensionPanel: the window goes back inside a smaller area") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect first = harness.panel().windowRect();
  harness.down(first.x + 100.0F, first.y + 10.0F);
  harness.move(700.0F, 500.0F);
  harness.up();
  // The area shrinks to 400 by 300.
  for (uint32_t index = 0U; index < 2U; ++index) {
    ImGui::NewFrame();
    ui::Theme::apply(harness.look().theme);
    const Rect small{0.0F, 40.0F, 400.0F, 300.0F};
    harness.panel().draw(small, true, harness.look());
    ImGui::EndFrame();
  }
  const Rect inside = harness.panel().windowRect();
  CHECK(inside.x + inside.width <= 400.5F);
  CHECK(inside.y + inside.height <= 340.5F);
  CHECK(inside.x >= -0.5F);
  CHECK(inside.y >= 39.5F);
}

TEST_CASE("ExtensionPanel: the window gets its size back when the area grows") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  const Rect first = harness.panel().windowRect();
  const auto drawIn = [&harness](const Rect& i_area) {
    for (uint32_t index = 0U; index < 2U; ++index) {
      ImGui::NewFrame();
      ui::Theme::apply(harness.look().theme);
      harness.panel().draw(i_area, true, harness.look());
      ImGui::EndFrame();
    }
  };
  drawIn({0.0F, 40.0F, 400.0F, 180.0F});
  const Rect small = harness.panel().windowRect();
  CHECK(small.height < first.height);
  drawIn({0.0F, 40.0F, 400.0F, 600.0F});
  const Rect big = harness.panel().windowRect();
  CHECK(big.width == Approx(first.width));
  CHECK(big.height == Approx(first.height));
}

TEST_CASE(
    "ExtensionPanel: cards taller than the window scroll with the wheel") {
  std::string script;
  for (uint32_t index = 0U; index < 6U; ++index) {
    script += "card:add(ui.IconButton{ icon = 'mic', text = 'B" +
              std::to_string(index) +
              "', onPressed = function() adbDeviceChannel.shell('b" +
              std::to_string(index) + "') end })\n";
  }
  Harness harness({{"a", script}});
  // Make the window short: 6 buttons need 6 * 62 and more.
  Rect window = harness.panel().windowRect();
  harness.down(window.x + window.width - 6.0F, window.y + window.height - 6.0F);
  harness.move(window.x + window.width, window.y + 200.0F);
  harness.up();
  window = harness.panel().windowRect();
  REQUIRE(window.height < 300.0F);
  // The last button is below the window: scroll to it.
  harness.move(window.x + 100.0F, window.y + 100.0F);
  for (uint32_t index = 0U; index < 8U; ++index) {
    ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
    harness.frames(2U);
  }
  const Rect last = harness.rectOf(0U, 6U);
  CHECK(last.y > window.y + window.height);  // by the layout without scroll
  // After the scroll the last card item is in the window: press where it is.
  // The scroll is at most the content less the body, so the end of the content
  // is at the bottom of the body.
  const float bottom = window.y + window.height - 1.0F;
  harness.click(window.x + window.width / 2.0F, bottom - 8.0F - 28.0F - 6.0F);
  CHECK(has(harness.device.calls, "shell b5"));
}

TEST_CASE(
    "ExtensionPanel: a Custom area draws and takes the mouse in its hit "
    "areas") {
  Harness harness({{"a", R"(
    local pressed = 0
    card:add(ui.Custom{ width = 120, height = 60,
      draw = function(ui)
        ui.rect(0, 0, 120, 60, { fill = "raised", radius = 4 })
        ui.text(4, 4, "FAN", { size = "small", fill = "dim" })
        local h = ui.hit("slider", 10, 20, 100, 20)
        if h.pressed then adbDeviceChannel.shell("slider down") end
        if h.released then adbDeviceChannel.shell("slider up") end
      end,
      release_all = function() adbDeviceChannel.shell("release_all") end })
  )"}});
  REQUIRE_FALSE(harness.plugin(0U).error().has_value());
  const Rect area = harness.rectOf(0U, 1U);
  harness.down(area.x + 50.0F, area.y + 30.0F);
  CHECK(has(harness.device.calls, "shell slider down"));
  harness.up();
  CHECK(has(harness.device.calls, "shell slider up"));
  // The mouse going up lets the area go.
  CHECK(has(harness.device.calls, "shell release_all"));
}

TEST_CASE(
    "ExtensionPanel: a Custom area is let go when the panel is not enabled") {
  Harness harness({{"a", R"(
    card:add(ui.Custom{ width = 120, height = 60,
      draw = function(ui) ui.hit("a", 0, 0, 120, 60) end,
      release_all = function() adbDeviceChannel.shell("release_all") end })
  )"}});
  const Rect area = harness.rectOf(0U, 1U);
  harness.down(area.x + 50.0F, area.y + 30.0F);
  CHECK_FALSE(has(harness.device.calls, "shell release_all"));
  harness.enabled = false;
  harness.frames(2U);
  CHECK(has(harness.device.calls, "shell release_all"));
}

TEST_CASE("ExtensionPanel: a Custom area that fails is shown as an error") {
  Harness harness({{"a", R"(
    card:add(ui.Custom{ width = 120, height = 60,
      draw = function(ui) ui.rect(0, 0, 1, 1, { fill = "mauve" }) end })
  )"}});
  CHECK(harness.plugin(0U).error().has_value());
  harness.frames(3U);
}

TEST_CASE("ExtensionPanel: no area draws nothing") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  ImGui::NewFrame();
  harness.panel().draw({0.0F, 0.0F, 0.0F, 0.0F}, true, harness.look());
  ImGui::EndFrame();
}

TEST_CASE("ExtensionPanel: a light theme draws as well") {
  Harness harness({{"a", KEYS_AND_KNOB}});
  ui::Look light = harness.look();
  light.theme = ui::THEME_ID_GRAPHITE_LIGHT;
  for (uint32_t index = 0U; index < 3U; ++index) {
    ImGui::NewFrame();
    ui::Theme::apply(light.theme);
    harness.panel().draw(BOUNDS, false, light);
    ImGui::EndFrame();
  }
}

TEST_CASE(
    "ExtensionPanel: onPressed runs on the press and onReleased on the "
    "release") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A",
      onPressed = function() adbDeviceChannel.shell("down") end,
      onReleased = function() adbDeviceChannel.shell("up") end })
  )"}});
  const Point at = harness.centerOf(0U, 0U);
  harness.down(at.x, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell down"});
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell down", "shell up"});
}

TEST_CASE(
    "ExtensionPanel: a second press of a button whose task runs ends it") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A",
      onPressed = function()
        local stop <close> = setmetatable({}, { __close = function()
          adbDeviceChannel.shell("stopped")
        end })
        adbDeviceChannel.shell("started")
        while true do task.sleep(1000) end
      end,
      onReleased = function() adbDeviceChannel.shell("released") end })
  )"}});
  const Point at = harness.centerOf(0U, 0U);
  harness.click(at.x, at.y);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell started", "shell released"});
  // The task loops: the second press ends it, and runs nothing else.
  harness.click(at.x, at.y);
  CHECK(harness.device.calls == std::vector<std::string>{"shell started",
                                                         "shell released",
                                                         "shell stopped"});
  // The third starts it again.
  harness.click(at.x, at.y);
  CHECK(harness.device.calls.size() == 5U);
  CHECK(harness.device.calls[3] == "shell started");
}

TEST_CASE(
    "ExtensionPanel: a button with onReleased only runs it on the release") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A",
      onReleased = function() adbDeviceChannel.shell("up") end })
  )"}});
  const Point at = harness.centerOf(0U, 0U);
  harness.down(at.x, at.y);
  CHECK(harness.device.calls.empty());
  harness.up();
  CHECK(harness.device.calls == std::vector<std::string>{"shell up"});
}

TEST_CASE("ExtensionPanel: the knob's onPressed and onReleased") {
  Harness harness({{"a", R"(
    card:add(ui.RotaryControl{
      nudges = 8, size = 160,
      center = { onPressed = function() adbDeviceChannel.shell("c down") end,
                 onReleased = function() adbDeviceChannel.shell("c up") end },
      nudge = { onPressed = function(d) adbDeviceChannel.shell(d .. " down") end,
                onReleased = function(d) adbDeviceChannel.shell(d .. " up") end } })
  )"}});
  const Point at = harness.centerOf(0U, 0U);
  harness.down(at.x, at.y);
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell c down", "shell c up"});
  harness.device.calls.clear();
  harness.down(at.x + 70.0F, at.y);  // the right nudge
  CHECK(harness.device.calls == std::vector<std::string>{"shell right down"});
  harness.up();
  CHECK(harness.device.calls ==
        std::vector<std::string>{"shell right down", "shell right up"});
}

TEST_CASE(
    "ExtensionPanel: the answer of adbDeviceChannel.exec comes in a frame") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A", onPressed = function()
      local out = adbDeviceChannel.exec("getprop a")
      adbDeviceChannel.shell("got " .. tostring(out))
    end })
  )"}});
  harness.clickItem(0U, 0U);
  CHECK(harness.device.calls == std::vector<std::string>{"exec getprop a"});
  // Nothing has come yet.
  harness.frames(3U);
  CHECK(harness.device.calls.size() == 1U);
  harness.device.answers.push_back({1U, EXEC_STATUS_OK, "yes"});
  harness.frames(1U);
  CHECK(harness.device.calls ==
        std::vector<std::string>{"exec getprop a", "shell got yes"});
  // An answer that no plugin waits for is dropped.
  harness.device.answers.push_back({77U, EXEC_STATUS_OK, "lost"});
  harness.frames(2U);
  CHECK(harness.device.calls.size() == 2U);
}

TEST_CASE("ExtensionPanel: an answer after a reload is dropped") {
  Harness harness({{"a", R"(
    card:add(ui.IconButton{ icon = "mic", text = "A", onPressed = function()
      adbDeviceChannel.exec("ls")
      adbDeviceChannel.shell("late")
    end })
  )"}});
  harness.clickItem(0U, 0U);
  harness.host().reload();
  harness.frames(2U);
  harness.device.answers.push_back({1U, EXEC_STATUS_OK, "x"});
  harness.frames(2U);
  CHECK(harness.device.calls == std::vector<std::string>{"exec ls"});
  CHECK_FALSE(harness.plugin(0U).error().has_value());
}

namespace {

const char* const SLIDER_SCRIPT = R"(
  slider = ui.Slider{ min = 0, max = 10, step = 1, value = 5,
    onChanged = function(value) adbDeviceChannel.shell("changed " .. value) end }
  card:add(slider)
)";

const Slider& sliderOf(Harness& i_harness) {
  const auto& column =
      std::get<GridLayout>(Harness::treeOf(i_harness.plugin(0U)).node);
  return std::get<Slider>(column.cells.at(0U)->node);
}

SliderParts partsOf(const Harness& i_harness) {
  return SliderGeometry::partsOf(i_harness.rectOf(0U, 1U));
}

Point centerOf(const Rect& i_rect) {
  return {i_rect.x + i_rect.width / 2.0F, i_rect.y + i_rect.height / 2.0F};
}

}  // namespace

TEST_CASE("ExtensionPanel: the buttons of a slider move it one step") {
  Harness harness({{"a", SLIDER_SCRIPT}});
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.click(more.x, more.y);
  CHECK(sliderOf(harness).value == 6.0);
  CHECK(harness.device.calls == std::vector<std::string>{"shell changed 6"});
  const Point less = centerOf(parts.less);
  harness.click(less.x, less.y);
  harness.click(less.x, less.y);
  CHECK(sliderOf(harness).value == 4.0);
  CHECK(harness.device.calls == std::vector<std::string>{"shell changed 6",
                                                         "shell changed 5",
                                                         "shell changed 4"});
}

TEST_CASE("ExtensionPanel: a button at the end of the range changes nothing") {
  Harness harness({{"a", R"(
    card:add(ui.Slider{ min = 0, max = 2, step = 1, value = 2,
      onChanged = function(value) adbDeviceChannel.shell("changed " .. value) end })
  )"}});
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.click(more.x, more.y);
  CHECK(harness.device.calls.empty());
  CHECK(sliderOf(harness).value == 2.0);
}

TEST_CASE("ExtensionPanel: a click on the track puts the thumb there") {
  Harness harness({{"a", SLIDER_SCRIPT}});
  const SliderParts parts = partsOf(harness);
  const float x = SliderGeometry::thumbX(parts, 0.8);
  harness.down(x, parts.line);
  CHECK(sliderOf(harness).value == 8.0);
  harness.up();
  CHECK(harness.device.calls == std::vector<std::string>{"shell changed 8"});
}

TEST_CASE(
    "ExtensionPanel: a drag moves the thumb, and calls onChanged for each "
    "value") {
  Harness harness({{"a", SLIDER_SCRIPT}});
  const SliderParts parts = partsOf(harness);
  harness.down(SliderGeometry::thumbX(parts, 0.5), parts.line);
  // The value was 5 already: no change at all.
  CHECK(harness.device.calls.empty());
  harness.move(SliderGeometry::thumbX(parts, 0.7), parts.line);
  harness.move(SliderGeometry::thumbX(parts, 0.7), parts.line);
  harness.move(SliderGeometry::thumbX(parts, 0.9),
               parts.line + 60.0F);  // off the track
  CHECK(sliderOf(harness).value == 9.0);
  // The mouse goes far past the end: the value stops at max.
  harness.move(parts.track.x + parts.track.width + 400.0F, parts.line);
  CHECK(sliderOf(harness).value == 10.0);
  harness.move(parts.track.x - 400.0F, parts.line);
  CHECK(sliderOf(harness).value == 0.0);
  harness.up();
  const std::vector<std::string> expected = {
      "shell changed 7", "shell changed 9", "shell changed 10",
      "shell changed 0"};
  CHECK(harness.device.calls == expected);
  // After the release the mouse does not move it.
  harness.move(SliderGeometry::thumbX(parts, 0.3), parts.line);
  CHECK(sliderOf(harness).value == 0.0);
}

TEST_CASE("ExtensionPanel: a button that is held repeats") {
  Harness harness({{"a", R"(
    card:add(ui.Slider{ min = 0, max = 100, step = 1,
      onChanged = function(value) adbDeviceChannel.shell("v " .. value) end })
  )"}});
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.down(more.x, more.y);
  CHECK(harness.device.calls.size() == 1U);
  harness.frames(60U);  // one second
  CHECK(harness.device.calls.size() > 5U);
  harness.up();
  const size_t count = harness.device.calls.size();
  harness.frames(60U);
  CHECK(harness.device.calls.size() == count);
}

TEST_CASE("ExtensionPanel: a slider does nothing while the panel is disabled") {
  Harness harness({{"a", SLIDER_SCRIPT}});
  harness.enabled = false;
  harness.frames(2U);
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.click(more.x, more.y);
  harness.down(SliderGeometry::thumbX(parts, 0.9), parts.line);
  harness.up();
  CHECK(sliderOf(harness).value == 5.0);
  CHECK(harness.device.calls.empty());
}

TEST_CASE("ExtensionPanel: a slider with no onChanged still moves") {
  Harness harness({{"a", R"(
    card:add(ui.Slider{ min = 0, max = 1, step = 0.25 })
  )"}});
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.click(more.x, more.y);
  CHECK(sliderOf(harness).value == 0.25);
  CHECK(harness.device.calls.empty());
}

TEST_CASE("ExtensionPanel: an error in onChanged turns the plugin off") {
  Harness harness({{"a", R"(
    card:add(ui.Slider{ min = 0, max = 5, step = 1,
      onChanged = function(value) error("no") end })
  )"}});
  const SliderParts parts = partsOf(harness);
  const Point more = centerOf(parts.more);
  harness.click(more.x, more.y);
  CHECK(harness.plugin(0U).error().has_value());
}

TEST_CASE("ExtensionPanel: a script sets the value from a command's answer") {
  Harness harness({{"a", R"(
    local s = ui.Slider{ min = 0, max = 100, step = 1 }
    card:add(s)
    card:add(ui.IconButton{ icon = "mic", text = "Read", onPressed = function()
      s:setValue(tonumber(adbDeviceChannel.exec("settings get x")))
    end })
  )"}});
  harness.clickItem(0U, 2U);
  harness.device.answers.push_back({1U, EXEC_STATUS_OK, "42\n"});
  harness.frames(2U);
  CHECK(sliderOf(harness).value == 42.0);
  CHECK_FALSE(harness.plugin(0U).error().has_value());
}

}  // namespace iv::plugin

namespace iv::plugin {
namespace {

const char* const ONE_BUTTON = R"(
  card:add(ui.IconButton{ icon = "volume-2", text = "Vol+",
    onPressed = function() scrcpyChannel.key("VOLUME_UP", "down") end,
    onReleased = function() scrcpyChannel.key("VOLUME_UP", "up") end })
)";

const char* const TALL = R"(
  card:add(ui.RotaryControl{ size = 160 })
  card:add(ui.RotaryControl{ size = 160 })
)";

}  // namespace

TEST_CASE("ExtensionPanel: Grid puts the cards of a wide window in columns") {
  Harness harness(
      {{"a", TALL}, {"b", ONE_BUTTON}, {"c", ONE_BUTTON}, {"d", ONE_BUTTON}});
  // 300 wide: one column, as wide as the body.
  Rect a = harness.card("a");
  CHECK(a.width == Approx(PANEL_WIDTH - 2.0F * PANEL_BODY_PADDING));
  CHECK(harness.card("b").y > a.y + a.height);

  harness.widen(900.0F);
  const Rect window = harness.panel().windowRect();
  REQUIRE(window.width == Approx(900.0F).margin(1.0));
  // (884 + 8) / 290: three columns.
  const float body = window.width - 2.0F * PANEL_BODY_PADDING;
  const float column = (body - 2.0F * PANEL_CARD_GAP) / 3.0F;
  a = harness.card("a");
  const Rect b = harness.card("b");
  const Rect c = harness.card("c");
  const Rect d = harness.card("d");
  CHECK(a.width == Approx(column).margin(0.01));
  CHECK(b.x == Approx(a.x + column + PANEL_CARD_GAP).margin(0.01));
  CHECK(c.x == Approx(b.x + column + PANEL_CARD_GAP).margin(0.01));
  CHECK(b.y == Approx(a.y));
  CHECK(c.y == Approx(a.y));
  // The tall card fills the first column: d goes under b, the left of the two
  // short ones.
  CHECK(d.x == Approx(b.x));
  CHECK(d.y == Approx(b.y + b.height + PANEL_CARD_GAP));
  CHECK(harness.choices.empty());
}

TEST_CASE("ExtensionPanel: a button of the wide window works in its column") {
  Harness harness({{"a", TALL}, {"b", ONE_BUTTON}});
  harness.widen(900.0F);
  const Rect card = harness.card("b");
  const float top = card.y + 1.0F + PANEL_CARD_PADDING +
                    PANEL_CARD_TITLE_HEIGHT + PANEL_CARD_PADDING;
  harness.down(card.x + card.width / 2.0F, top + ICON_BUTTON_HEIGHT / 2.0F);
  CHECK(has(harness.device.calls, "key down 24"));
  harness.up();
  CHECK(has(harness.device.calls, "key up 24"));
}

TEST_CASE(
    "ExtensionPanel: Single shows one card, at most 420 wide, in the middle") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}});
  harness.widen(900.0F);
  harness.clickMode(PANEL_MODE_SINGLE);
  REQUIRE(harness.choices.size() == 1U);
  CHECK(harness.choices[0].mode == PANEL_MODE_SINGLE);
  CHECK(harness.choices[0].chosen.empty());
  CHECK(harness.panel().choice().mode == PANEL_MODE_SINGLE);

  const Rect window = harness.panel().windowRect();
  REQUIRE(harness.panel().cardRect("a").has_value());
  CHECK_FALSE(harness.panel().cardRect("b").has_value());
  const Rect a = harness.card("a");
  CHECK(a.width == Approx(PANEL_SINGLE_MAX_WIDTH));
  CHECK(a.x + a.width / 2.0F == Approx(window.x + window.width / 2.0F));
  // Under the drop-down.
  CHECK(a.y == Approx(window.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING +
                      PANEL_PICK_HEIGHT + PANEL_BODY_PADDING));

  // Back to Grid.
  harness.clickMode(PANEL_MODE_GRID);
  REQUIRE(harness.choices.size() == 2U);
  CHECK(harness.choices[1].mode == PANEL_MODE_GRID);
  CHECK(harness.panel().cardRect("b").has_value());
}

TEST_CASE("ExtensionPanel: a click on the shown mode does nothing") {
  Harness harness({{"a", ONE_BUTTON}});
  harness.clickMode(PANEL_MODE_GRID);
  CHECK(harness.choices.empty());
  CHECK(harness.device.calls.empty());
}

TEST_CASE("ExtensionPanel: Single in a narrow window is as wide as the body") {
  Harness harness({{"a", ONE_BUTTON}}, {PANEL_MODE_SINGLE, "a", {}});
  const Rect window = harness.panel().windowRect();
  const Rect a = harness.card("a");
  CHECK(a.width == Approx(window.width - 2.0F * PANEL_BODY_PADDING));
  CHECK(a.x == Approx(window.x + PANEL_BODY_PADDING));
}

TEST_CASE("ExtensionPanel: the drop-down of Single chooses the plugin") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}, {"c", ONE_BUTTON}},
                  {PANEL_MODE_SINGLE, "", {}});
  CHECK(harness.panel().cardRect("a").has_value());
  harness.pick(2U);
  REQUIRE(harness.choices.size() == 1U);
  CHECK(harness.choices[0] == PanelChoice{PANEL_MODE_SINGLE, "c", {}});
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  CHECK(harness.panel().cardRect("c").has_value());
  // The press on the list is not a press on the card under it.
  CHECK(harness.device.calls.empty());
}

TEST_CASE(
    "ExtensionPanel: Single shows the first plugin if the chosen one is not "
    "there") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_SINGLE, "gone", {}});
  CHECK(harness.panel().cardRect("a").has_value());
  CHECK_FALSE(harness.panel().cardRect("b").has_value());
  // Not written until the user chooses.
  CHECK(harness.choices.empty());
  CHECK(harness.panel().choice().chosen == "gone");
}

TEST_CASE("ExtensionPanel: Single keeps its plugin through a reload") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_SINGLE, "b", {}});
  CHECK(harness.panel().cardRect("b").has_value());
  harness.host().reload();
  harness.frames(2U);
  CHECK(harness.panel().cardRect("b").has_value());
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
}

TEST_CASE("ExtensionPanel: Single with no plugins draws only the drop-down") {
  Harness harness({}, {PANEL_MODE_SINGLE, "", {}});
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  harness.frames(2U);
}

// ---- The plugins that Grid shows

TEST_CASE(
    "ExtensionPanel: a check box in the Grid list hides and shows a card") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}, {"c", ONE_BUTTON}});
  CHECK(harness.panel().cardRect("b").has_value());
  harness.openList();
  harness.clickOption(1U);
  REQUIRE(harness.choices.size() == 1U);
  CHECK(harness.choices[0].mode == PANEL_MODE_GRID);
  CHECK(harness.choices[0].hidden == std::vector<std::string>{"b"});
  CHECK_FALSE(harness.panel().cardRect("b").has_value());
  CHECK(harness.panel().cardRect("a").has_value());
  CHECK(harness.panel().cardRect("c").has_value());
  // The list stays open: the next click on it is one more change.
  harness.clickOption(0U);
  REQUIRE(harness.choices.size() == 2U);
  CHECK(harness.choices[1].hidden == std::vector<std::string>{"a", "b"});
  harness.clickOption(1U);
  REQUIRE(harness.choices.size() == 3U);
  CHECK(harness.choices[2].hidden == std::vector<std::string>{"a"});
  CHECK(harness.panel().cardRect("b").has_value());
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  // The clicks on the list are not presses on the cards under it.
  CHECK(harness.device.calls.empty());
}

TEST_CASE("ExtensionPanel: the shown cards fill the columns from the left") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}, {"c", ONE_BUTTON}},
                  {PANEL_MODE_GRID, "", {"a"}});
  const Rect window = harness.panel().windowRect();
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  // b is the first card now: at the top left of the body.
  const Rect b = harness.card("b");
  CHECK(b.x == Approx(window.x + PANEL_BODY_PADDING));
  CHECK(b.y == Approx(window.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING +
                      PANEL_PICK_HEIGHT + PANEL_BODY_PADDING));
}

TEST_CASE("ExtensionPanel: a hidden id with no plugin hides nothing") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_GRID, "", {"gone"}});
  CHECK(harness.panel().cardRect("a").has_value());
  CHECK(harness.panel().cardRect("b").has_value());
  CHECK(harness.choices.empty());
  // It stays kept when the user changes another.
  harness.openList();
  harness.clickOption(0U);
  REQUIRE(harness.choices.size() == 1U);
  CHECK(harness.choices[0].hidden == std::vector<std::string>{"a", "gone"});
}

TEST_CASE("ExtensionPanel: with all plugins hidden, Grid draws no card") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_GRID, "", {"a", "b"}});
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  CHECK_FALSE(harness.panel().cardRect("b").has_value());
  // A click in the empty body is no press.
  const Rect window = harness.panel().windowRect();
  harness.click(window.x + window.width / 2.0F,
                window.y + window.height - 20.0F);
  CHECK(harness.device.calls.empty());
  // Checking one shows it again.
  harness.openList();
  harness.clickOption(1U);
  CHECK(harness.panel().cardRect("b").has_value());
}

TEST_CASE("ExtensionPanel: Single lists and shows a plugin that Grid hides") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_SINGLE, "", {"b"}});
  harness.pick(1U);
  REQUIRE(harness.choices.size() == 1U);
  CHECK(harness.choices[0].chosen == "b");
  CHECK(harness.choices[0].hidden == std::vector<std::string>{"b"});
  CHECK(harness.panel().cardRect("b").has_value());
  // Back in Grid, it is still hidden.
  harness.clickMode(PANEL_MODE_GRID);
  CHECK_FALSE(harness.panel().cardRect("b").has_value());
}

TEST_CASE("ExtensionPanel: a reload keeps the plugins that Grid hides") {
  Harness harness({{"a", ONE_BUTTON}, {"b", ONE_BUTTON}},
                  {PANEL_MODE_GRID, "", {"a"}});
  harness.host().reload();
  harness.frames(2U);
  CHECK_FALSE(harness.panel().cardRect("a").has_value());
  CHECK(harness.panel().cardRect("b").has_value());
  CHECK(harness.panel().choice().hidden == std::vector<std::string>{"a"});
}

TEST_CASE("ExtensionPanel: Grid with no plugins draws only the drop-down") {
  Harness harness({});
  harness.openList();
  harness.clickOption(0U);
  CHECK(harness.choices.empty());
}

}  // namespace iv::plugin
