// The window drawn by Dear ImGui without a window of the system, with the
// fonts of the desktop app, and given mouse and key events. The widgets are
// stand-ins that say how much room they were given.

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "iv/integrated/ui/IntegratedView.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

constexpr float WIDTH = 1600.0F;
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
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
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
      ui::Theme::apply(m_look.mode);
      Widgets widgets;
      widgets.scrcpy = [this] { scrcpy = ImGui::GetContentRegionAvail(); };
      widgets.terminal = [this] { terminal = ImGui::GetContentRegionAvail(); };
      widgets.logcat = [this] { logcat = ImGui::GetContentRegionAvail(); };
      IntegratedView::draw(
          state, m_look, memory,
          mvu::Dispatch<IntegratedMsg>([this](IntegratedMsg i_msg) {
            sent.push_back(std::move(i_msg));
          }),
          widgets);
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
  std::vector<IntegratedMsg> sent;
  ImVec2 scrcpy;
  ImVec2 terminal;
  ImVec2 logcat;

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
  io.AddMousePosEvent(WIDTH / 2.0F, edge);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  viewer.frames(2U);
  io.AddMousePosEvent(WIDTH / 2.0F, edge + 100.0F);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  viewer.frames(2U);
  CHECK(viewer.memory.topHeight > before);

  const float sideBefore = viewer.memory.terminalWidth;
  const float side = viewer.terminal.x + 2.0F;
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
    viewer.click(20.0F, HEIGHT - 20.0F);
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
  for (float x = 60.0F; x < 700.0F && !viewer.has<DevicesRetryPressed>();
       x += 12.0F) {
    viewer.click(x, BAR / 2.0F);
  }
  CHECK(viewer.has<DevicesRetryPressed>());
}

TEST_CASE("IntegratedView: a pick from the drop-down is sent") {
  Viewer viewer;
  // Open the drop-down, then click its second row.
  viewer.click(100.0F, BAR / 2.0F);
  for (float y = BAR + 8.0F; y < BAR + 120.0F && !viewer.has<DevicePicked>();
       y += 10.0F) {
    viewer.click(100.0F, y);
    if (!viewer.has<DevicePicked>()) {
      viewer.click(100.0F, BAR / 2.0F);
    }
  }
  CHECK(viewer.has<DevicePicked>());
}

}  // namespace iv::integrated
