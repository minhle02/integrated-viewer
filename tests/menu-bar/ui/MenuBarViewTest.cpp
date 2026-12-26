// The menu bar and its dialog, drawn by Dear ImGui without a window of the
// system, with the fonts of the desktop app, and given mouse and key events.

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

#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/FullWindow.h"
#include "iv/ui/Theme.h"
#include "iv/ui/ThemeDropdown.h"

namespace iv::menubar {
namespace {

constexpr float WINDOW_WIDTH = 1600.0F;
constexpr float HEIGHT = 1000.0F;
// The menu bar is as high as a toolbar.
constexpr float BAR = 40.0F;
// The theme drop-down ends at the right end of the bar, with room after it.
constexpr float RIGHT = WINDOW_WIDTH - ui::SPACING_8;
constexpr float THEME_LEFT = RIGHT - ui::ThemeDropdown::WIDTH;
// The device drop-down, 250 wide, ends before the divider, without View.
constexpr float DIVIDER = ui::SPACING_12 + 1.0F + ui::SPACING_12;
constexpr float DEVICE_X = THEME_LEFT - DIVIDER - 125.0F;
// View, just before the theme drop-down.
constexpr float VIEW_X = THEME_LEFT - ui::SPACING_8 - 20.0F;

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
    io.ConfigMacOSXBehaviors = false;
    // What Dear ImGui copies is kept here, not on the clipboard of the system.
    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    platform.Platform_ClipboardUserData = this;
    platform.Platform_SetClipboardTextFn = [](ImGuiContext* const i_context,
                                              const char* const i_text) {
      static_cast<Viewer*>(i_context->PlatformIO.Platform_ClipboardUserData)
          ->copied = i_text;
    };
    platform.Platform_GetClipboardTextFn = [](ImGuiContext* const i_context) {
      return static_cast<Viewer*>(
                 i_context->PlatformIO.Platform_ClipboardUserData)
          ->copied.c_str();
    };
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
      const mvu::Dispatch<MenuBarMsg> send([this](MenuBarMsg i_msg) {
        sent.push_back(i_msg);
        // As the runtime would, for the theme.
        if (const auto* const picked = std::get_if<ThemePicked>(&i_msg)) {
          state.theme = picked->name;
        }
      });
      ui::FullWindow::begin("window");
      MenuBarView::draw({.state = state,
                         .devices = devices,
                         .title = title,
                         .view = view ? &*view : nullptr},
                        m_look, send);
      ui::FullWindow::end();
      ChangeDeviceDialog::draw(state, "Changing device will stop it all.",
                               m_look, send);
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
    for (const MenuBarMsg& msg : sent) {
      if (std::holds_alternative<T>(msg)) {
        return true;
      }
    }
    return false;
  }

  void drag(const float i_fromX, const float i_toX, const float i_y) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_fromX, i_y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    io.AddMousePosEvent(i_toX, i_y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U);
  }

  void copy() {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_C, true);
    frames(2U);
    io.AddKeyEvent(ImGuiKey_C, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frames(2U);
  }

  MenuBarState state;
  bool devices = true;
  std::string title;
  std::optional<ViewPanel> view;
  std::vector<MenuBarMsg> sent;
  std::string copied;

 private:
  FontFiles m_fontFiles;
  ui::Look m_look;
};

// A state with a feature that is active, and another device asked for.
void askForChange(Viewer& o_viewer) {
  o_viewer.state.chosen = "R1";
  o_viewer.state.pending = "R2";
  o_viewer.state.active.set(2U);
  o_viewer.frames(3U);
}

}  // namespace

TEST_CASE(
    "ChangeDeviceDialog: the dialog is closed until a device is pending") {
  Viewer viewer;
  CHECK(viewer.dialog() == nullptr);
  askForChange(viewer);
  CHECK(viewer.dialog() != nullptr);
  viewer.state.pending.reset();
  viewer.frames(3U);
  CHECK(viewer.dialog() == nullptr);
}

TEST_CASE("ChangeDeviceDialog: Yes confirms the change") {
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

TEST_CASE(
    "ChangeDeviceDialog: No, Escape and a click outside cancel the change") {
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
    viewer.click(20.0F, HEIGHT - 20.0F);
    CHECK(viewer.has<ChangeCancelled>());
    CHECK_FALSE(viewer.has<ChangeConfirmed>());
  }
}

TEST_CASE("ChangeDeviceDialog: a click on the dialog itself does not cancel") {
  Viewer viewer;
  askForChange(viewer);
  const ImGuiWindow* const dialog = viewer.dialog();
  REQUIRE(dialog != nullptr);
  viewer.click(dialog->Pos.x + 30.0F, dialog->Pos.y + 30.0F);
  CHECK_FALSE(viewer.has<ChangeCancelled>());
  CHECK_FALSE(viewer.has<ChangeConfirmed>());
}

TEST_CASE("MenuBarView: when adb is not reachable the bar offers Retry") {
  Viewer viewer;
  viewer.state.devicesError = base::Error{base::ERROR_CODE_IO, "no server"};
  viewer.frames(3U);
  // The button is in the bar, after the drop-down. Find it by trying.
  for (uint32_t step = 0U; step < 60U && !viewer.has<DevicesRetryPressed>();
       ++step) {
    viewer.click(THEME_LEFT - (12.0F * static_cast<float>(step)), BAR / 2.0F);
  }
  CHECK(viewer.has<DevicesRetryPressed>());
}

TEST_CASE("MenuBarView: a pick from the drop-down is sent") {
  Viewer viewer;
  // Open the drop-down, then click its second row.
  viewer.click(DEVICE_X, BAR / 2.0F);
  for (uint32_t step = 0U; step < 12U && !viewer.has<DevicePicked>(); ++step) {
    viewer.click(DEVICE_X, BAR + 8.0F + (10.0F * static_cast<float>(step)));
    if (!viewer.has<DevicePicked>()) {
      viewer.click(DEVICE_X, BAR / 2.0F);
    }
  }
  CHECK(viewer.has<DevicePicked>());
}

// The middle of row i_index of the theme list, which opens under the button
// at the right end of the menu bar. A line comes before each theme but the
// first.
// The top of the theme list, under the button in the middle of the bar.
constexpr float THEME_LIST_TOP =
    BAR / 2.0F + ui::CONTROL_HEIGHT / 2.0F + ui::SPACING_2 + ui::SPACING_4;

// The middle of a theme's row. System is the first row, and a line comes
// before each theme.
float themeRow(const uint32_t i_id) {
  constexpr float GAP = ui::SPACING_8 + 1.0F;
  const uint32_t gaps = i_id / 2U + 1U;
  return THEME_LIST_TOP +
         ui::CONTROL_HEIGHT * (static_cast<float>(i_id) + 1.5F) +
         GAP * static_cast<float>(gaps);
}

TEST_CASE("MenuBarView: the theme drop-down at the right end sends the pick") {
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

TEST_CASE("MenuBarView: the theme drop-down stays when adb is not reachable") {
  Viewer viewer;
  viewer.state.devicesError = base::Error{base::ERROR_CODE_IO, "no server"};
  viewer.frames(3U);
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_GRAPHITE_LIGHT));
  CHECK(viewer.state.theme == std::optional<std::string>("graphite-light"));
}

TEST_CASE("MenuBarView: without devices, the bar has the theme only") {
  Viewer viewer;
  viewer.devices = false;
  viewer.frames(3U);
  // Where the drop-down of the devices would be, nothing opens.
  viewer.click(DEVICE_X, BAR / 2.0F);
  for (uint32_t step = 0U; step < 12U; ++step) {
    viewer.click(DEVICE_X, BAR + 8.0F + (10.0F * static_cast<float>(step)));
  }
  CHECK_FALSE(viewer.has<DevicePicked>());
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_STONE_LIGHT));
  CHECK(viewer.state.theme == std::optional<std::string>("stone-light"));
}

TEST_CASE("MenuBarView: without devices, adb is not offered as a retry") {
  Viewer viewer;
  viewer.devices = false;
  viewer.state.devicesError = base::Error{base::ERROR_CODE_IO, "no server"};
  viewer.frames(3U);
  for (uint32_t step = 0U; step < 110U; ++step) {
    viewer.click(60.0F + (12.0F * static_cast<float>(step)), BAR / 2.0F);
  }
  CHECK_FALSE(viewer.has<DevicesRetryPressed>());
}

TEST_CASE("MenuBarView: the title is at the left end, and is copied") {
  Viewer viewer;
  viewer.title = "AAOS-48213";
  viewer.frames(3U);
  // A drag across all of it selects it, and Ctrl+C copies it.
  viewer.drag(ui::SPACING_8 + 1.0F, 300.0F, BAR / 2.0F);
  viewer.copy();
  CHECK(viewer.copied == "AAOS-48213");
  // The groups at the right end still work.
  viewer.click(DEVICE_X, BAR / 2.0F);
  viewer.click(DEVICE_X, BAR + 8.0F + ui::CONTROL_HEIGHT * 1.5F);
  CHECK(viewer.has<DevicePicked>());
}

TEST_CASE("MenuBarView: a long title leaves room for the right end") {
  Viewer viewer;
  viewer.title = std::string(400U, 'W');
  viewer.frames(3U);
  // The title is cut at 360 points, so the device drop-down is in its place.
  viewer.click(DEVICE_X, BAR / 2.0F);
  viewer.click(DEVICE_X, BAR + 8.0F + ui::CONTROL_HEIGHT * 1.5F);
  CHECK(viewer.has<DevicePicked>());
}

TEST_CASE("MenuBarView: View opens the panel of the page, which closes it") {
  Viewer viewer;
  uint32_t drawn = 0U;
  bool chosen = false;
  viewer.view = ViewPanel{.draw = [&](const ui::Look& /*look*/) {
    ++drawn;
    return chosen;
  }};
  viewer.frames(3U);
  CHECK(drawn == 0U);
  viewer.click(VIEW_X, BAR / 2.0F);
  CHECK(drawn > 0U);
  // The page's choice closes the panel.
  chosen = true;
  viewer.frames(3U);
  const uint32_t closedAt = drawn;
  viewer.frames(3U);
  CHECK(drawn == closedAt);
}

TEST_CASE("MenuBarView: Escape closes the View panel") {
  Viewer viewer;
  uint32_t drawn = 0U;
  viewer.view = ViewPanel{.draw = [&](const ui::Look& /*look*/) {
    ++drawn;
    return false;
  }};
  viewer.frames(3U);
  viewer.click(VIEW_X, BAR / 2.0F);
  REQUIRE(drawn > 0U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  viewer.frames(2U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
  viewer.frames(2U);
  const uint32_t closedAt = drawn;
  viewer.frames(3U);
  CHECK(drawn == closedAt);
}

TEST_CASE("MenuBarView: View of a page with no view settings is off") {
  Viewer viewer;
  viewer.view = ViewPanel{.offReason = "The Logcat page has no view settings"};
  viewer.frames(3U);
  viewer.click(VIEW_X, BAR / 2.0F);
  // Nothing opened: a click under it hits no list.
  viewer.click(VIEW_X, BAR + 30.0F);
  CHECK(viewer.sent.empty());
  // The theme drop-down is still at the right end.
  viewer.click(WINDOW_WIDTH - 90.0F, BAR / 2.0F);
  viewer.click(WINDOW_WIDTH - 90.0F, themeRow(ui::THEME_ID_STONE_LIGHT));
  CHECK(viewer.state.theme == std::optional<std::string>("stone-light"));
}

TEST_CASE("MenuBarView: the theme is the one picked, or follows the system") {
  CHECK(MenuBarView::themeOf("slate-dark", false) == ui::THEME_ID_SLATE_DARK);
  CHECK(MenuBarView::themeOf("studio-light", true) ==
        ui::THEME_ID_STUDIO_LIGHT);
  CHECK(MenuBarView::themeOf(std::nullopt, true) == ui::THEME_ID_GRAPHITE_DARK);
  CHECK(MenuBarView::themeOf(std::nullopt, false) ==
        ui::THEME_ID_GRAPHITE_LIGHT);
  // A name that no theme has, as an old settings file could hold.
  CHECK(MenuBarView::themeOf("neon-dark", false) ==
        ui::THEME_ID_GRAPHITE_LIGHT);
}

}  // namespace iv::menubar
