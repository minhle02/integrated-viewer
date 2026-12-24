// The window drawn by Dear ImGui without a window of the system, with the
// fonts of the desktop app, and given mouse and key events. The widgets are
// stand-ins that say how much room they were given.

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/integrated/ui/IntegratedView.h"
#include "iv/integrated/ui/ShellView.h"
#include "iv/platform/MappedFile.h"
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
// The device bar is as high as a toolbar.
constexpr float BAR = 40.0F;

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
    state.devices = {{"R1", ports::DEVICE_STATUS_READY},
                     {"R2", ports::DEVICE_STATUS_READY}};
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
      Widgets widgets;
      widgets.scrcpy = [this] { scrcpy = ImGui::GetContentRegionAvail(); };
      widgets.terminal = [this] { terminal = ImGui::GetContentRegionAvail(); };
      widgets.logcat = [this] { logcat = ImGui::GetContentRegionAvail(); };
      Pages pages;
      pages.integrated = [this, &widgets] {
        IntegratedView::draw(m_look, memory, widgets);
      };
      pages.logcat = [this] { logcatPage = ImGui::GetContentRegionAvail(); };
      const std::optional<size_t> pressed = ShellView::draw(
          state, m_look,
          mvu::Dispatch<IntegratedMsg>([this](IntegratedMsg i_msg) {
            sent.push_back(i_msg);
            // As the runtime would, for the page.
            if (const auto* const picked = std::get_if<PagePicked>(&i_msg)) {
              state.page = picked->page;
            }
            if (const auto* const picked = std::get_if<ThemePicked>(&i_msg)) {
              state.theme = picked->name;
            }
          }),
          pages, buttons);
      if (pressed) {
        pressedButtons.push_back(*pressed);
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

  // The window of the dialog, once it is open.
  const ImGuiWindow* dialog() const {
    for (const ImGuiWindow* const window :
         ImGui::GetCurrentContext()->Windows) {
      if (std::string(window->Name) == "change-device" && window->WasActive) {
        return window;
      }
    }
    return nullptr;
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

  IntegratedState state;
  IntegratedViewMemory memory;
  std::vector<RailButton> buttons;     // under the pages of the rail
  std::vector<size_t> pressedButtons;  // the index of each press that came
  std::vector<IntegratedMsg> sent;
  ImVec2 scrcpy;
  ImVec2 terminal;
  ImVec2 logcat;
  ImVec2 logcatPage;

 private:
  FontFiles m_fontFiles;
  ui::Look m_look;
};

// A state with a widget that is active, and another device asked for.
void askForChange(Viewer& o_viewer) {
  o_viewer.state.chosen = "R1";
  o_viewer.state.pending = "R2";
  o_viewer.state.active.set(WIDGET_LOGCAT);
  o_viewer.frames(3U);
}

}  // namespace

TEST_CASE(
    "IntegratedView: the scrcpy widget is above, the terminal and the log "
    "below") {
  Viewer viewer;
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
  viewer.memory.terminalWidth = 0.99F;
  viewer.frames(2U);
  CHECK(viewer.terminal.y >= 120.0F);
  CHECK(viewer.logcat.x >= 320.0F);
  viewer.memory.topHeight = 0.01F;
  viewer.memory.terminalWidth = 0.01F;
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

  const float sideBefore = viewer.memory.terminalWidth;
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
  CHECK(viewer.memory.terminalWidth < sideBefore);
}

TEST_CASE("IntegratedView: the dialog is closed until a device is pending") {
  Viewer viewer;
  CHECK(viewer.dialog() == nullptr);
  askForChange(viewer);
  CHECK(viewer.dialog() != nullptr);
  viewer.state.pending.reset();
  viewer.frames(3U);
  CHECK(viewer.dialog() == nullptr);
}

TEST_CASE("IntegratedView: Yes confirms the change") {
  Viewer viewer;
  askForChange(viewer);
  const ImGuiWindow* const dialog = viewer.dialog();
  REQUIRE(dialog != nullptr);
  // The buttons are in the last row, at the right: No, then Yes.
  viewer.click(dialog->Pos.x + dialog->Size.x - 16.0F - 36.0F,
               dialog->Pos.y + dialog->Size.y - 16.0F - 12.0F);
  CHECK(viewer.has<ChangeConfirmed>());
  CHECK_FALSE(viewer.has<ChangeCancelled>());
}

TEST_CASE("IntegratedView: No, Escape and a click outside cancel the change") {
  SECTION("No") {
    Viewer viewer;
    askForChange(viewer);
    const ImGuiWindow* const dialog = viewer.dialog();
    REQUIRE(dialog != nullptr);
    viewer.click(dialog->Pos.x + dialog->Size.x - 16.0F - 72.0F - 8.0F - 36.0F,
                 dialog->Pos.y + dialog->Size.y - 16.0F - 12.0F);
    CHECK(viewer.has<ChangeCancelled>());
    CHECK_FALSE(viewer.has<ChangeConfirmed>());
  }
  SECTION("Escape") {
    Viewer viewer;
    askForChange(viewer);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    viewer.frames(2U);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    viewer.frames(2U);
    CHECK(viewer.has<ChangeCancelled>());
  }
  SECTION("a click outside") {
    Viewer viewer;
    askForChange(viewer);
    viewer.click(RAIL + 20.0F, HEIGHT - 20.0F);
    CHECK(viewer.has<ChangeCancelled>());
    CHECK_FALSE(viewer.has<ChangeConfirmed>());
  }
}

TEST_CASE("IntegratedView: a click on the dialog itself does not cancel") {
  Viewer viewer;
  askForChange(viewer);
  const ImGuiWindow* const dialog = viewer.dialog();
  REQUIRE(dialog != nullptr);
  viewer.click(dialog->Pos.x + 30.0F, dialog->Pos.y + 30.0F);
  CHECK_FALSE(viewer.has<ChangeCancelled>());
  CHECK_FALSE(viewer.has<ChangeConfirmed>());
}

TEST_CASE("IntegratedView: when adb is not reachable the bar offers Retry") {
  Viewer viewer;
  viewer.state.devicesError = base::Error{base::ERROR_CODE_IO, "no server"};
  viewer.frames(3U);
  // The button is in the bar, after the drop-down. Find it by trying.
  for (float x = RAIL + 60.0F;
       x < RAIL + 700.0F && !viewer.has<DevicesRetryPressed>(); x += 12.0F) {
    viewer.click(x, BAR / 2.0F);
  }
  CHECK(viewer.has<DevicesRetryPressed>());
}

TEST_CASE("IntegratedView: a pick from the drop-down is sent") {
  Viewer viewer;
  // Open the drop-down, then click its second row.
  viewer.click(RAIL + 100.0F, BAR / 2.0F);
  for (float y = BAR + 8.0F; y < BAR + 120.0F && !viewer.has<DevicePicked>();
       y += 10.0F) {
    viewer.click(RAIL + 100.0F, y);
    if (!viewer.has<DevicePicked>()) {
      viewer.click(RAIL + 100.0F, BAR / 2.0F);
    }
  }
  CHECK(viewer.has<DevicePicked>());
}

// The middle of row i_index of the theme list, which opens under the button
// at the right end of the device bar. A line comes before each theme but the
// first.
// The top of the theme list, under the button in the middle of the bar.
constexpr float THEME_LIST_TOP =
    BAR / 2.0F + ui::CONTROL_HEIGHT / 2.0F + ui::SPACING_2 + ui::SPACING_4;

// The middle of a theme's row. System is the first row, and a line comes
// before each theme.
float themeRow(const uint32_t i_id) {
  constexpr float GAP = ui::SPACING_8 + 1.0F;
  return THEME_LIST_TOP +
         ui::CONTROL_HEIGHT * (static_cast<float>(i_id) + 1.5F) +
         GAP * static_cast<float>(i_id / 2U + 1U);
}

TEST_CASE("DeviceBar: the theme drop-down at the right end sends the pick") {
  Viewer viewer;
  CHECK_FALSE(viewer.state.theme.has_value());
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_STONE_LIGHT));
  CHECK(viewer.state.theme == std::optional<std::string>("stone-light"));
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_DEEP_DARK));
  CHECK(viewer.state.theme == std::optional<std::string>("deep-dark"));
  // System: no name, so the theme follows the system again.
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F,
               THEME_LIST_TOP + ui::CONTROL_HEIGHT * 0.5F);
  const auto* const last = std::get_if<ThemePicked>(&viewer.sent.back());
  REQUIRE(last != nullptr);
  CHECK_FALSE(last->name.has_value());
  CHECK_FALSE(viewer.state.theme.has_value());
}

TEST_CASE("DeviceBar: the theme drop-down stays when adb is not reachable") {
  Viewer viewer;
  viewer.state.devicesError = base::Error{base::ERROR_CODE_IO, "no server"};
  viewer.frames(3U);
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_GRAPHITE_LIGHT));
  CHECK(viewer.state.theme == std::optional<std::string>("graphite-light"));
}

TEST_CASE("ShellView: the theme is the one picked, or follows the system") {
  CHECK(ShellView::themeOf("slate-dark", false) == ui::THEME_ID_SLATE_DARK);
  CHECK(ShellView::themeOf("studio-light", true) == ui::THEME_ID_STUDIO_LIGHT);
  CHECK(ShellView::themeOf(std::nullopt, true) == ui::THEME_ID_GRAPHITE_DARK);
  CHECK(ShellView::themeOf(std::nullopt, false) == ui::THEME_ID_GRAPHITE_LIGHT);
  // A name that no theme has, as an old settings file could hold.
  CHECK(ShellView::themeOf("neon-dark", false) == ui::THEME_ID_GRAPHITE_LIGHT);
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

TEST_CASE("ShellView: the keys do not pick a page while the dialog is open") {
  Viewer viewer;
  askForChange(viewer);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  io.AddKeyEvent(ImGuiKey_2, true);
  viewer.frames(2U);
  io.AddKeyEvent(ImGuiKey_2, false);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.frames(2U);
  CHECK(viewer.state.page == PAGE_INTEGRATED);
}

}  // namespace iv::integrated
