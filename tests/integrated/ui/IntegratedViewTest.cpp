// The window drawn by Dear ImGui without a window of the system, with the
// fonts of the desktop app, and given mouse and key events. The widgets are
// stand-ins that say how much room they were given.

#include <imgui.h>
#include <imgui_internal.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/integrated/ui/AlignPicker.h"
#include "iv/integrated/ui/ChangeLayoutDialog.h"
#include "iv/integrated/ui/IntegratedView.h"
#include "iv/integrated/ui/LayoutPicker.h"
#include "iv/integrated/ui/ShellView.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

constexpr float WINDOW_WIDTH = 1600.0F;
// The rail is at the left, and the pages have the rest.
constexpr float RAIL = 68.0F;
constexpr float WIDTH = WINDOW_WIDTH - RAIL;
constexpr float HEIGHT = 1000.0F;
// The menu bar is as high as a toolbar. Here an item of that height stands
// in for it.
constexpr float BAR = 40.0F;
// Where the stand-in of the View panel is.
constexpr float PANEL_X = 300.0F;
constexpr float PANEL_Y = 100.0F;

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

class Viewer {
 public:
  Viewer() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WINDOW_WIDTH, HEIGHT);
    // So that Ctrl is the command key on every system the tests run on.
    io.ConfigMacOSXBehaviors = false;
    const auto fonts = ui::Fonts::load(m_fontFiles.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    frames(3U);
  }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() { ImGui::DestroyContext(); }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      drawn.reset();
      Widgets widgets;
      for (size_t widget = 0U; widget < widgets.size(); ++widget) {
        widgets.at(widget) = [this, widget] {
          drawn.set(widget);
          sizes.at(widget) = ImGui::GetContentRegionAvail();
        };
      }
      Pages pages;
      pages.bar = [](const Page /*page*/) { ImGui::Dummy(ImVec2(1.0F, BAR)); };
      pages.integrated = [this, &widgets] {
        IntegratedView::draw(m_look, memory, LAYOUTS.at(state.layout), widgets);
      };
      pages.logcat = [this] { logcatPage = ImGui::GetContentRegionAvail(); };
      pages.settings = [this] {
        settingsPage = ImGui::GetContentRegionAvail();
      };
      pages.plugin = [this](const PluginPageRef& i_page) {
        drawnPluginPages.push_back(i_page);
      };
      const mvu::Dispatch<IntegratedMsg> dispatch(
          [this](const IntegratedMsg& i_msg) {
            sent.push_back(i_msg);
            // As the runtime would.
            state = IntegratedUpdate::apply(state, i_msg).state;
          });
      const std::optional<size_t> pressed =
          ShellView::draw(state, m_look, dispatch, pages, buttons, railPages);
      if (pressed) {
        pressedButtons.push_back(*pressed);
      }
      // The View panel stands in a window of its own here.
      if (pickerOpen) {
        ImGui::SetNextWindowPos(ImVec2(PANEL_X, PANEL_Y));
        ImGui::Begin(
            "panel", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);
        if (LayoutPicker::draw(state.layout, m_look, dispatch)) {
          ++picks;
        }
        lastCard = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
        AlignPicker::draw(state, m_look, dispatch);
        lastAlign = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
        ImGui::End();
      }
      ChangeLayoutDialog::draw(state, "Changing the layout will stop it.",
                               m_look, dispatch);
      // A dialog of the app, as the menu bar's is.
      if (ui::Dialog::begin({.id = "dialog", .open = dialogOpen}, m_look)
              .visible) {
        ui::Dialog::end();
      }
      ImGui::EndFrame();
    }
  }

  void click(const float i_x, const float i_y) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_x, i_y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U);
  }

  template <class T>
  bool has() const {
    for (const IntegratedMsg& msg : sent) {
      if (std::holds_alternative<T>(msg)) {
        return true;
      }
    }
    return false;
  }

  const ImGuiWindow* window(const std::string& i_name) const {
    for (const ImGuiWindow* const found : ImGui::GetCurrentContext()->Windows) {
      if (std::string(found->Name) == i_name && found->WasActive) {
        return found;
      }
    }
    return nullptr;
  }

  IntegratedState state;
  bool dialogOpen = false;
  bool pickerOpen = false;
  uint32_t picks = 0U;  // the frames in which the picker returned true
  std::array<ImVec2, 2> lastCard;  // its corners, in the last frame
  // The buttons of the last row of the alignments, in the last frame.
  std::array<ImVec2, 2> lastAlign;
  WidgetSet drawn;  // in the last frame
  std::array<ImVec2, WIDGET_MAX> sizes;
  IntegratedViewMemory memory;
  std::vector<RailButton> buttons;  // under the pages of the rail
  std::vector<RailPage> railPages;  // of the plugins, after Logcat
  std::vector<PluginPageRef> drawnPluginPages;
  std::vector<size_t> pressedButtons;  // the index of each press that came
  std::vector<IntegratedMsg> sent;
  ImVec2& scrcpy = sizes.at(WIDGET_SCRCPY);
  ImVec2& terminal = sizes.at(WIDGET_TERMINAL);
  ImVec2& logcat = sizes.at(WIDGET_LOGCAT);
  ImVec2 logcatPage;
  ImVec2 settingsPage;

 private:
  FontFiles m_fontFiles;
  ui::Look m_look;
};

}  // namespace

TEST_CASE(
    "IntegratedView: the scrcpy widget is above, the terminal and the log "
    "below") {
  const Viewer viewer;
  const float body = HEIGHT - BAR;
  CHECK(viewer.scrcpy.x == WIDTH);
  CHECK(viewer.scrcpy.y ==
        static_cast<float>(static_cast<int32_t>(0.52F * body)));
  CHECK(viewer.terminal.x ==
        static_cast<float>(static_cast<int32_t>(0.46F * WIDTH)));
  CHECK(viewer.terminal.y > 0.0F);
  CHECK(viewer.terminal.y == viewer.logcat.y);
  CHECK(viewer.terminal.x + 4.0F + viewer.logcat.x == WIDTH);
  CHECK(viewer.scrcpy.y + 4.0F + viewer.terminal.y == body);
}

TEST_CASE("IntegratedView: each widget has a smallest size") {
  Viewer viewer;
  viewer.memory.topHeight = 0.99F;
  viewer.memory.lowerLeftWidth = 0.99F;
  viewer.frames(2U);
  CHECK(viewer.terminal.y >= 120.0F);
  CHECK(viewer.logcat.x >= 320.0F);
  viewer.memory.topHeight = 0.01F;
  viewer.memory.lowerLeftWidth = 0.01F;
  viewer.frames(2U);
  CHECK(viewer.scrcpy.y >= 160.0F);
  CHECK(viewer.terminal.x >= 280.0F);
}

TEST_CASE("IntegratedView: a drag of the splitters changes the sizes") {
  Viewer viewer;
  const float before = viewer.memory.topHeight;
  const float edge = BAR + viewer.scrcpy.y + 2.0F;
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(RAIL + WIDTH / 2.0F, edge);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  viewer.frames(2U);
  io.AddMousePosEvent(RAIL + WIDTH / 2.0F, edge + 100.0F);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  viewer.frames(2U);
  CHECK(viewer.memory.topHeight > before);

  const float sideBefore = viewer.memory.lowerLeftWidth;
  const float side = RAIL + viewer.terminal.x + 2.0F;
  const float low = BAR + viewer.scrcpy.y + 4.0F + 100.0F;
  io.AddMousePosEvent(side, low);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  viewer.frames(2U);
  io.AddMousePosEvent(side - 80.0F, low);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  viewer.frames(2U);
  CHECK(viewer.memory.lowerLeftWidth < sideBefore);
}

TEST_CASE("ShellView: the bar is above the page") {
  Viewer viewer;
  viewer.click(RAIL / 2.0F, 4.0F + 48.0F + 2.0F + 24.0F);
  viewer.frames(2U);
  CHECK(viewer.logcatPage.y == HEIGHT - BAR);
}

TEST_CASE("ShellView: the rail shows each page, and the page has the rest") {
  Viewer viewer;
  CHECK(viewer.state.page == PAGE_INTEGRATED);
  CHECK(viewer.logcatPage.x == 0.0F);
  // The second item of the rail.
  viewer.click(RAIL / 2.0F, 4.0F + 48.0F + 2.0F + 24.0F);
  CHECK(viewer.state.page == PAGE_LOGCAT);
  viewer.frames(2U);
  CHECK(viewer.logcatPage.x == WIDTH);
  CHECK(viewer.logcatPage.y == HEIGHT - BAR);
  // The first.
  viewer.click(RAIL / 2.0F, 4.0F + 24.0F);
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

TEST_CASE("ShellView: the page shown is not picked again") {
  Viewer viewer;
  viewer.click(RAIL / 2.0F, 4.0F + 24.0F);
  CHECK_FALSE(viewer.has<PagePicked>());
}

TEST_CASE("ShellView: Ctrl+2 and Ctrl+1 pick the pages") {
  Viewer viewer;
  const auto chord = [&viewer](const ImGuiKey i_key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    viewer.frames(2U);
    io.AddKeyEvent(i_key, true);
    viewer.frames(2U);
    io.AddKeyEvent(i_key, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    viewer.frames(2U);
  };
  chord(ImGuiKey_2);
  CHECK(viewer.state.page == PAGE_LOGCAT);
  chord(ImGuiKey_1);
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

TEST_CASE("ShellView: the gear at the bottom of the rail shows the settings") {
  Viewer viewer;
  viewer.buttons = {{ui::ICON_PLUS, "First"}};
  viewer.frames(3U);
  viewer.click(RAIL / 2.0F, HEIGHT - 4.0F - 24.0F);
  CHECK(viewer.state.page == PAGE_SETTINGS);
  CHECK(viewer.pressedButtons.empty());
  viewer.frames(2U);
  CHECK(viewer.settingsPage.x == WIDTH);
  CHECK(viewer.settingsPage.y == HEIGHT - BAR);
}

TEST_CASE("ShellView: Ctrl+, picks the settings page") {
  Viewer viewer;
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  viewer.frames(2U);
  io.AddKeyEvent(ImGuiKey_Comma, true);
  viewer.frames(2U);
  io.AddKeyEvent(ImGuiKey_Comma, false);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.frames(2U);
  CHECK(viewer.state.page == PAGE_SETTINGS);
}

TEST_CASE("ShellView: the pages of the plugins follow Logcat") {
  Viewer viewer;
  viewer.railPages = {
      {ui::ICON_PLUS, "Apps", {.plugin = "app-manager", .id = "apps"}},
      {ui::ICON_SEARCH, "Find", {.plugin = "finder", .id = "find"}}};
  viewer.buttons = {{ui::ICON_PLUS, "Button"}};
  viewer.frames(3U);
  // The pages end at 4 + 48 + 2 + 48; the first plugin page is 16 below.
  const float first = 4.0F + 48.0F + 2.0F + 48.0F + 16.0F;
  viewer.click(RAIL / 2.0F, first + 48.0F + 2.0F + 24.0F);
  CHECK(viewer.state.page == PAGE_PLUGIN);
  CHECK(viewer.state.pluginPage.plugin == "finder");
  REQUIRE_FALSE(viewer.drawnPluginPages.empty());
  CHECK(viewer.drawnPluginPages.back().id == "find");
  // The button of the app is 16 under the last page.
  viewer.click(RAIL / 2.0F, first + (2.0F * 50.0F) + 16.0F + 24.0F);
  CHECK(viewer.pressedButtons.size() == 1U);
  CHECK(viewer.state.page == PAGE_PLUGIN);
  viewer.click(RAIL / 2.0F, 4.0F + 24.0F);
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

TEST_CASE("Rail: the pages that do not fit go into More") {
  // 1000 high: 830 between the top items and the gear, 50 for each item,
  // and 16 before the first page.
  using Pages = std::vector<RailPage>;
  const std::vector<RailButton> buttons(2U);
  CHECK(Rail::fittingPages(1000.0F, Pages(16U), {}) == 16U);
  CHECK(Rail::fittingPages(1000.0F, Pages(17U), {}) == 15U);
  CHECK(Rail::fittingPages(1000.0F, Pages(40U), {}) == 15U);
  // The buttons take room too.
  CHECK(Rail::fittingPages(1000.0F, Pages(17U), buttons) == 12U);
  // No room: all in More.
  CHECK(Rail::fittingPages(200.0F, Pages(3U), {}) == 0U);
}

TEST_CASE("ShellView: More shows the pages that do not fit") {
  Viewer viewer;
  // Two in More: its menu fits under the mouse.
  for (int32_t each = 0; each < 17; ++each) {
    const std::string id = "p" + std::to_string(each);
    viewer.railPages.push_back(
        {ui::ICON_PLUS, id, {.plugin = "many", .id = id}});
  }
  viewer.frames(3U);
  // More is in place of the 16th page.
  const float more = 4.0F + 48.0F + 2.0F + 48.0F + 16.0F + (15.0F * 50.0F);
  viewer.click(RAIL / 2.0F, more + 24.0F);
  // The menu opened at the mouse: its first item is a little under it.
  CHECK(viewer.state.page == PAGE_INTEGRATED);
  viewer.click(RAIL / 2.0F + 30.0F, more + 24.0F + 12.0F);
  CHECK(viewer.state.page == PAGE_PLUGIN);
  CHECK(viewer.state.pluginPage.id == "p15");
}

TEST_CASE("ShellView: the buttons of the app are under the pages") {
  Viewer viewer;
  viewer.buttons = {{ui::ICON_PLUS, "First"}, {ui::ICON_SEARCH, "Second"}};
  viewer.frames(3U);
  // The pages end at 4 + 48 + 2 + 48; the first button is 16 below, and the
  // second 2 below the first.
  const float first = 4.0F + 48.0F + 2.0F + 48.0F + 16.0F;
  const float second = first + 48.0F + 2.0F;
  viewer.click(RAIL / 2.0F, second + 24.0F);
  REQUIRE(viewer.pressedButtons.size() == 1U);
  CHECK(viewer.pressedButtons[0] == 1U);
  viewer.click(RAIL / 2.0F, first + 24.0F);
  REQUIRE(viewer.pressedButtons.size() == 2U);
  CHECK(viewer.pressedButtons[1] == 0U);
}

TEST_CASE("ShellView: a button of the app does not change the page") {
  Viewer viewer;
  viewer.buttons = {{ui::ICON_PLUS, "First"}};
  viewer.frames(3U);
  viewer.click(RAIL / 2.0F, 4.0F + 48.0F + 2.0F + 48.0F + 16.0F + 24.0F);
  REQUIRE(viewer.pressedButtons.size() == 1U);
  CHECK_FALSE(viewer.has<PagePicked>());
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

TEST_CASE("ShellView: a title that is too wide for the rail is cut") {
  Viewer viewer;
  viewer.buttons = {{ui::ICON_PLUS, "A very long title indeed for a button"}};
  viewer.frames(3U);
  // It is still one item, 60 wide, and a press at its edge is a press.
  viewer.click(RAIL / 2.0F, 4.0F + 48.0F + 2.0F + 48.0F + 16.0F + 24.0F);
  CHECK(viewer.pressedButtons.size() == 1U);
}

TEST_CASE("ShellView: the keys do not pick a page while a dialog is open") {
  Viewer viewer;
  viewer.dialogOpen = true;
  viewer.frames(3U);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  io.AddKeyEvent(ImGuiKey_2, true);
  viewer.frames(2U);
  io.AddKeyEvent(ImGuiKey_2, false);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.frames(2U);
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

TEST_CASE("IntegratedView: each layout draws its widgets, and no other") {
  Viewer viewer;
  CHECK(viewer.drawn ==
        IntegratedUpdate::widgetsOf(LAYOUT_MIRROR_TERMINAL_LOGCAT));
  const ImVec2 logcat = viewer.logcat;
  viewer.state.layout = LAYOUT_TWO_MIRRORS_TERMINAL;
  viewer.frames(2U);
  CHECK(viewer.drawn ==
        IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS_TERMINAL));
  // The second mirror has the place of the log.
  CHECK(viewer.sizes.at(WIDGET_SCRCPY_2).x == logcat.x);
  CHECK(viewer.sizes.at(WIDGET_SCRCPY_2).y == logcat.y);
  // The child area of each widget is named after it.
  const auto shown = [](const std::string& i_child) {
    for (const ImGuiWindow* const found : ImGui::GetCurrentContext()->Windows) {
      if (std::string(found->Name).find("/" + i_child + "_") !=
              std::string::npos &&
          found->WasActive) {
        return true;
      }
    }
    return false;
  };
  CHECK(shown("scrcpy-2"));
  CHECK(shown("scrcpy"));
  CHECK_FALSE(shown("logcat"));

  viewer.state.layout = LAYOUT_TWO_MIRRORS_LOGCAT;
  viewer.frames(2U);
  CHECK(viewer.drawn == IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS_LOGCAT));
  // The second mirror is at the lower left, where the terminal was, and the
  // log is at the lower right, as in the first layout.
  CHECK(viewer.sizes.at(WIDGET_SCRCPY_2).x == viewer.terminal.x);
  CHECK(viewer.sizes.at(WIDGET_LOGCAT).x == logcat.x);
}

TEST_CASE(
    "IntegratedView: in Two mirrors the second mirror has all the width, and "
    "the side splitter stays") {
  Viewer viewer;
  viewer.memory.lowerLeftWidth = 0.3F;
  viewer.state.layout = LAYOUT_TWO_MIRRORS;
  viewer.frames(2U);
  CHECK(viewer.drawn == IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS));
  const float body = HEIGHT - BAR;
  const ImVec2 second = viewer.sizes.at(WIDGET_SCRCPY_2);
  CHECK(second.x == WIDTH);
  CHECK(viewer.scrcpy.y + 4.0F + second.y == body);
  // No side splitter: a drag where it was does not move it.
  ImGuiIO& io = ImGui::GetIO();
  const float side = RAIL + (0.3F * WIDTH) + 2.0F;
  const float low = BAR + viewer.scrcpy.y + 4.0F + 100.0F;
  io.AddMousePosEvent(side, low);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  viewer.frames(2U);
  io.AddMousePosEvent(side + 80.0F, low);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  viewer.frames(2U);
  CHECK(viewer.memory.lowerLeftWidth == 0.3F);
  // Back to a layout with two lower widgets: the share is as it was.
  viewer.state.layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  viewer.frames(2U);
  CHECK(viewer.terminal.x ==
        static_cast<float>(static_cast<int32_t>(0.3F * WIDTH)));
}

TEST_CASE("LayoutPicker: a click on a picture picks that layout") {
  Viewer viewer;
  viewer.pickerOpen = true;
  viewer.frames(3U);
  // Two rows of two cards, 10 apart. The fourth card is the last item, at the
  // lower right.
  const ImVec2 from = viewer.lastCard[0];
  const ImVec2 to = viewer.lastCard[1];
  const float width = to.x - from.x;
  const float height = to.y - from.y;
  CHECK(width >= 180.0F);
  const float right = (from.x + to.x) / 2.0F;
  const float left = right - 10.0F - width;
  const float lower = (from.y + to.y) / 2.0F;
  const float upper = lower - 10.0F - height;
  const std::array<std::pair<ImVec2, Layout>, LAYOUT_MAX> cards{{
      {ImVec2(right, upper), LAYOUT_TWO_MIRRORS_TERMINAL},
      {ImVec2(left, lower), LAYOUT_TWO_MIRRORS},
      {ImVec2(right, lower), LAYOUT_TWO_MIRRORS_LOGCAT},
      {ImVec2(left, upper), LAYOUT_MIRROR_TERMINAL_LOGCAT},
  }};
  size_t picks = 0U;
  for (const auto& [at, layout] : cards) {
    viewer.click(at.x, at.y);
    CHECK(viewer.state.layout == layout);
    CHECK(viewer.picks == ++picks);
  }
  // A click on the layout now sends it, which changes nothing.
  viewer.click(left, upper);
  CHECK(viewer.state.layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
  // A click in the gap between the rows picks nothing.
  viewer.click(left, from.y - 5.0F);
  CHECK(viewer.picks == picks + 1U);
}

TEST_CASE("AlignPicker: a row for each mirror of the layout") {
  Viewer viewer;
  viewer.pickerOpen = true;
  viewer.frames(3U);
  const std::array<ImVec2, 2> mirror = viewer.lastAlign;
  CHECK(mirror[0].y > viewer.lastCard[1].y);  // under the layouts
  viewer.state.layout = LAYOUT_TWO_MIRRORS_TERMINAL;
  viewer.frames(3U);
  const std::array<ImVec2, 2> second = viewer.lastAlign;
  // The row of the second mirror is under the first, and lines up with it.
  CHECK(second[0].y > mirror[1].y);
  CHECK(second[0].x == mirror[0].x);
  CHECK(second[1].x == mirror[1].x);
  // Each layout with the second mirror has its row.
  for (const Layout layout : {LAYOUT_TWO_MIRRORS, LAYOUT_TWO_MIRRORS_LOGCAT}) {
    viewer.state.layout = layout;
    viewer.frames(3U);
    CHECK(viewer.lastAlign[0].y == second[0].y);
  }
}

TEST_CASE("AlignPicker: a click picks the alignment of that row's mirror") {
  Viewer viewer;
  viewer.pickerOpen = true;
  viewer.state.layout = LAYOUT_TWO_MIRRORS_TERMINAL;
  viewer.frames(3U);
  const std::array<ImVec2, 2> row = viewer.lastAlign;
  const float middle = (row[0].y + row[1].y) / 2.0F;
  // Right is the last button.
  viewer.click(row[1].x - 10.0F, middle);
  CHECK(viewer.state.aligns.at(MIRROR_SECOND) == PICTURE_ALIGN_RIGHT);
  CHECK(viewer.state.aligns.at(MIRROR_FIRST) == PICTURE_ALIGN_CENTER);
  CHECK(viewer.picks == 0U);  // the panel stays open
  REQUIRE(viewer.sent.size() == 1U);
  // A click on the alignment that the mirror has sends nothing.
  viewer.click(row[1].x - 10.0F, middle);
  CHECK(viewer.sent.size() == 1U);
  // Left is the first button.
  viewer.click(row[0].x + 10.0F, middle);
  CHECK(viewer.state.aligns.at(MIRROR_SECOND) == PICTURE_ALIGN_LEFT);
}

namespace {

// The second mirror runs, and the user picks the layout without it.
void askForLayout(Viewer& o_viewer) {
  o_viewer.state.layout = LAYOUT_TWO_MIRRORS_TERMINAL;
  o_viewer.state.active = WidgetSet().set(WIDGET_SCRCPY_2);
  o_viewer.state =
      IntegratedUpdate::apply(o_viewer.state,
                              LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT})
          .state;
  o_viewer.frames(3U);
}

}  // namespace

TEST_CASE("ChangeLayoutDialog: it is open while a layout is pending") {
  Viewer viewer;
  CHECK(viewer.window("change-layout") == nullptr);
  askForLayout(viewer);
  CHECK(viewer.window("change-layout") != nullptr);
  CHECK(viewer.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
}

TEST_CASE("ChangeLayoutDialog: Yes changes the layout") {
  Viewer viewer;
  askForLayout(viewer);
  const ImGuiWindow* const dialog = viewer.window("change-layout");
  REQUIRE(dialog != nullptr);
  // The buttons are in the last row, at the right: No, then Yes.
  viewer.click(dialog->Pos.x + dialog->Size.x - 16.0F - 36.0F,
               dialog->Pos.y + dialog->Size.y - 16.0F - 12.0F);
  CHECK(viewer.has<LayoutConfirmed>());
  CHECK(viewer.state.layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
  viewer.frames(3U);
  CHECK(viewer.window("change-layout") == nullptr);
}

TEST_CASE("ChangeLayoutDialog: No, Escape and a click outside cancel") {
  SECTION("No") {
    Viewer viewer;
    askForLayout(viewer);
    const ImGuiWindow* const dialog = viewer.window("change-layout");
    REQUIRE(dialog != nullptr);
    viewer.click(dialog->Pos.x + dialog->Size.x - 16.0F - 72.0F - 8.0F - 36.0F,
                 dialog->Pos.y + dialog->Size.y - 16.0F - 12.0F);
    CHECK(viewer.has<LayoutCancelled>());
  }
  SECTION("Escape") {
    Viewer viewer;
    askForLayout(viewer);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    viewer.frames(2U);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    viewer.frames(2U);
    CHECK(viewer.has<LayoutCancelled>());
  }
  SECTION("a click outside") {
    Viewer viewer;
    askForLayout(viewer);
    viewer.click(RAIL + 20.0F, HEIGHT - 20.0F);
    CHECK(viewer.has<LayoutCancelled>());
  }
  Viewer viewer;
  askForLayout(viewer);
  viewer.click(RAIL + 20.0F, HEIGHT - 20.0F);
  CHECK_FALSE(viewer.has<LayoutConfirmed>());
  CHECK(viewer.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK_FALSE(viewer.state.pending.has_value());
}

}  // namespace iv::integrated
