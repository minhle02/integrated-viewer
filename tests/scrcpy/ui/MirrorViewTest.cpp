// The view drawn by Dear ImGui without a window, with the fonts of the desktop
// app, and given mouse events. The places clicked are those of this layout: a
// window of 1000 x 700, a toolbar 40 high, and a status line 22 high.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/ui/MirrorView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::scrcpy {
namespace {

constexpr float WIDTH = 1000.0F;
constexpr float HEIGHT = 700.0F;
// In the area of the picture: 40 under the top, 22 above the bottom.
constexpr float AREA_TOP = 40.0F;
constexpr float AREA_HEIGHT = HEIGHT - AREA_TOP - 22.0F;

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

class FakeScreen final : public Screen {
 public:
  void draw(const Rect& i_rect, const bool i_dimmed) override {
    ++drawn;
    lastRect = i_rect;
    lastDimmed = i_dimmed;
  }
  void hide() override { ++hidden; }

  uint32_t drawn = 0U;
  uint32_t hidden = 0U;
  Rect lastRect;
  bool lastDimmed = false;
};

class FakeOverlay final : public Overlay {
 public:
  void draw(const Rect& i_bounds, const OverlayFrame& i_frame,
            const ui::Look& /*i_look*/) override {
    ++drawn;
    lastBounds = i_bounds;
    lastEnabled = i_frame.enabled;
    lastPanelOpen = i_frame.panelOpen;
    lastDisplay = {i_frame.displayWidth, i_frame.displayHeight};
  }

  bool pointer(const OverlayPointer& i_event) override {
    pointers.push_back(i_event);
    return takes;
  }
  bool escape() override {
    ++escapes;
    return takes;
  }
  bool hasOverlay() const override { return layers; }

  uint32_t drawn = 0U;
  Rect lastBounds;
  bool lastEnabled = false;
  bool lastPanelOpen = false;
  VideoSize lastDisplay;
  // A plugin can draw: the overlay button shows.
  bool layers = false;
  // The overlay keeps each event of the mouse from the device.
  bool takes = false;
  std::vector<OverlayPointer> pointers;
  uint32_t escapes = 0U;
};

class Viewer {
 public:
  explicit Viewer(const bool i_withOverlay = false)
      : m_view(screen, i_withOverlay ? &overlay : nullptr) {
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
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() { ImGui::DestroyContext(); }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      m_view.draw(m_state, m_look,
                  mvu::Dispatch<MirrorMsg>([this](MirrorMsg i_msg) {
                    sent.push_back(std::move(i_msg));
                  }));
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
  const T* first() const {
    for (const MirrorMsg& msg : sent) {
      if (const T* const found = std::get_if<T>(&msg)) {
        return found;
      }
    }
    return nullptr;
  }

  MirrorState& state() { return m_state; }

  std::vector<MirrorMsg> sent;
  FakeScreen screen;
  FakeOverlay overlay;

 private:
  FontFiles m_fontFiles;
  ui::Look m_look;
  MirrorState m_state;
  MirrorView m_view;
};

MirrorState running() {
  MirrorState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
  state.chosen = "R1";
  state.displays = {{0U, 1920U, 1200U, "Built-in Screen"}};
  state.phase = MirrorRunning{"Tablet"};
  state.videoWidth = 800U;
  state.videoHeight = 1600U;
  state.ticket = 1U;
  return state;
}

}  // namespace

TEST_CASE(
    "MirrorView: every phase draws, with a picture only when there is a size") {
  Viewer viewer;
  CHECK(viewer.screen.drawn == 0U);
  CHECK(viewer.screen.hidden > 0U);

  viewer.state().devices = {{"R1", ports::DEVICE_STATUS_READY},
                            {"R2", ports::DEVICE_STATUS_UNAUTHORIZED}};
  viewer.frames(2U);
  viewer.state().chosen = "R1";
  viewer.state().phase = MirrorPushing{};
  viewer.frames(2U);
  viewer.state().phase = MirrorStarting{};
  viewer.frames(2U);
  CHECK(viewer.screen.drawn == 0U);

  viewer.state() = running();
  viewer.frames(2U);
  CHECK(viewer.screen.drawn > 0U);
  CHECK_FALSE(viewer.screen.lastDimmed);

  viewer.state().phase =
      MirrorStopped{base::Error{base::ERROR_CODE_IO, "gone"}};
  viewer.frames(2U);
  CHECK(viewer.screen.lastDimmed);

  viewer.state() = MirrorState{};
  viewer.state().devicesError = base::Error{base::ERROR_CODE_IO, "no adb"};
  viewer.frames(2U);
  viewer.state().phase = MirrorStopped{base::Error{base::ERROR_CODE_IO, "x"}};
  viewer.frames(2U);
}

TEST_CASE("MirrorView: the picture keeps the shape of the video") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  const Rect rect = viewer.screen.lastRect;
  CHECK(rect.height == AREA_HEIGHT);
  CHECK(rect.width * 2.0F == rect.height);
  CHECK(rect.x == (WIDTH - rect.width) / 2.0F);
  CHECK(rect.y == AREA_TOP);
}

TEST_CASE(
    "MirrorView: a press on the picture, a drag and a release are a touch") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  ImGuiIO& io = ImGui::GetIO();
  const float middleX = WIDTH / 2.0F;
  const float middleY = AREA_TOP + AREA_HEIGHT / 2.0F;
  io.AddMousePosEvent(middleX, middleY);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  viewer.frames(2U);
  // Off the picture, to the left: the touch goes on at the edge.
  io.AddMousePosEvent(10.0F, middleY);
  viewer.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  viewer.frames(2U);

  const Pointer* const down = viewer.first<Pointer>();
  REQUIRE(down != nullptr);
  CHECK(down->action == TOUCH_ACTION_DOWN);
  CHECK(down->x >= 399U);
  CHECK(down->x <= 400U);
  bool moved = false;
  const Pointer* up = nullptr;
  for (const MirrorMsg& msg : viewer.sent) {
    if (const auto* const pointer = std::get_if<Pointer>(&msg)) {
      if (pointer->action == TOUCH_ACTION_MOVE) {
        moved = true;
        CHECK(pointer->x == 0U);
      }
      if (pointer->action == TOUCH_ACTION_UP) {
        up = pointer;
      }
    }
  }
  CHECK(moved);
  REQUIRE(up != nullptr);
  CHECK(up->x == 0U);
}

TEST_CASE("MirrorView: a press on a bar starts no touch") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(100.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  for (const MirrorMsg& msg : viewer.sent) {
    if (const auto* const pointer = std::get_if<Pointer>(&msg)) {
      CHECK(pointer->action != TOUCH_ACTION_DOWN);
    }
  }
}

TEST_CASE("MirrorView: the wheel over the picture is sent") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  viewer.frames(2U);
  io.AddMouseWheelEvent(0.0F, 1.0F);
  viewer.frames(2U);
  const Wheel* const wheel = viewer.first<Wheel>();
  REQUIRE(wheel != nullptr);
  CHECK(wheel->dy == 1.0F);
}

TEST_CASE(
    "MirrorView: typed text goes to the device while the screen has the "
    "focus") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  viewer.sent.clear();
  ImGui::GetIO().AddInputCharacter('h');
  viewer.frames(2U);
  const TextTyped* const text = viewer.first<TextTyped>();
  REQUIRE(text != nullptr);
  CHECK(text->utf8 == "h");

  viewer.state().keyboardOn = false;
  viewer.sent.clear();
  ImGui::GetIO().AddInputCharacter('i');
  viewer.frames(2U);
  CHECK(viewer.first<TextTyped>() == nullptr);
}

TEST_CASE("MirrorView: the screen turns text input on while it has the focus") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  CHECK_FALSE(ImGui::GetIO().WantTextInput);
  viewer.click(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  viewer.frames(2U);
  CHECK(ImGui::GetIO().WantTextInput);

  viewer.state().keyboardOn = false;
  viewer.frames(2U);
  CHECK_FALSE(ImGui::GetIO().WantTextInput);
}

TEST_CASE("MirrorView: Stop is a button while a mirror runs") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  // The device, the display, then the action: 8 + 180 + 8 + 220 + 8 = 424.
  viewer.click(424.0F + 36.0F, 20.0F);
  CHECK(viewer.first<StopPressed>() != nullptr);
}

TEST_CASE("MirrorView: Start is a button when a ready device is chosen") {
  Viewer viewer;
  viewer.state().devices = {{"R1", ports::DEVICE_STATUS_READY}};
  viewer.state().chosen = "R1";
  viewer.frames(2U);
  viewer.click(424.0F + 36.0F, 20.0F);
  CHECK(viewer.first<StartPressed>() != nullptr);
}

TEST_CASE("MirrorView: Retry is a button when the devices cannot be known") {
  Viewer viewer;
  viewer.state().devicesError = base::Error{base::ERROR_CODE_IO, "no adb"};
  viewer.frames(2U);
  viewer.click(424.0F + 36.0F, 20.0F);
  CHECK(viewer.first<RetryPressed>() != nullptr);
}

// The right block ends 8 from the edge of the window: back is its first.
// Four buttons of 30, two gaps of 4, a divider with 12 on each side.
constexpr float BACK_X =
    WIDTH - 8.0F - (4.0F * 30.0F + 2.0F * 4.0F + 25.0F) + 15.0F;

TEST_CASE("MirrorView: the buttons of the device work while mirroring") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(BACK_X, 20.0F);
  const NavPressed* const nav = viewer.first<NavPressed>();
  REQUIRE(nav != nullptr);
  CHECK(nav->button == NAV_BUTTON_BACK);
}

TEST_CASE("MirrorView: the buttons of the device do nothing before a mirror") {
  Viewer idle;
  idle.state().devices = {{"R1", ports::DEVICE_STATUS_READY}};
  idle.frames(2U);
  idle.click(BACK_X, 20.0F);
  CHECK(idle.first<NavPressed>() == nullptr);
}

// The panel button is the last of the toolbar, 8 from the edge of the window.
constexpr float PANEL_X = WIDTH - 8.0F - 15.0F;

TEST_CASE("MirrorView: no overlay, no panel button") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(PANEL_X, 20.0F);
  CHECK(viewer.first<PanelToggled>() == nullptr);
  CHECK(viewer.overlay.drawn == 0U);
}

TEST_CASE("MirrorView: the panel button sends PanelToggled") {
  Viewer viewer(true);
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(PANEL_X, 20.0F);
  CHECK(viewer.first<PanelToggled>() != nullptr);
  // The buttons before it keep their places.
  viewer.sent.clear();
  viewer.click(BACK_X - 34.0F, 20.0F);
  const NavPressed* const nav = viewer.first<NavPressed>();
  REQUIRE(nav != nullptr);
  CHECK(nav->button == NAV_BUTTON_BACK);
}

// The swipe button goes in the middle of the toolbar, but at this width what
// is before it ends past the middle: Stop ends at 424 + 72. So the button is
// 12 after it.
constexpr float SWIPE_X = 424.0F + 72.0F + 12.0F + 15.0F;

TEST_CASE("MirrorView: the swipe button sends SwipeToggled while mirroring") {
  Viewer viewer;
  viewer.state() = running();
  viewer.frames(2U);
  viewer.click(SWIPE_X, 20.0F);
  CHECK(viewer.first<SwipeToggled>() != nullptr);
}

TEST_CASE("MirrorView: the swipe button does nothing before a mirror") {
  Viewer idle;
  idle.state().devices = {{"R1", ports::DEVICE_STATUS_READY}};
  idle.frames(2U);
  idle.click(SWIPE_X, 20.0F);
  CHECK(idle.first<SwipeToggled>() == nullptr);
}

TEST_CASE(
    "MirrorView: the mouse is a hand over the picture while a swipe is asked "
    "for") {
  Viewer viewer;
  viewer.state() = running();
  ImGui::GetIO().AddMousePosEvent(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  viewer.frames(2U);
  CHECK(ImGui::GetMouseCursor() != ImGuiMouseCursor_Hand);
  viewer.state().swipeArmed = true;
  viewer.frames(1U);
  CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
}

TEST_CASE("MirrorView: the overlay is drawn over the area in each frame") {
  Viewer viewer(true);
  viewer.state() = running();
  viewer.frames(2U);
  CHECK(viewer.overlay.drawn > 0U);
  CHECK_FALSE(viewer.overlay.lastPanelOpen);
  // The display is listed wide, and the picture is tall: turned as it is.
  CHECK(viewer.overlay.lastDisplay == VideoSize{1200U, 1920U});
  viewer.state().panelOpen = true;
  viewer.frames(2U);
  CHECK(viewer.overlay.lastPanelOpen);
  CHECK(viewer.overlay.lastEnabled);
  CHECK(viewer.overlay.lastBounds.x == 0.0F);
  CHECK(viewer.overlay.lastBounds.y == AREA_TOP);
  CHECK(viewer.overlay.lastBounds.width == WIDTH);
  CHECK(viewer.overlay.lastBounds.height == AREA_HEIGHT);
  viewer.state().phase = MirrorStopped{};
  viewer.frames(2U);
  CHECK_FALSE(viewer.overlay.lastEnabled);
}

TEST_CASE("MirrorView: the overlay button shows when a plugin can draw") {
  Viewer viewer(true);
  viewer.overlay.layers = true;
  viewer.state() = running();
  viewer.frames(2U);
  // The overlay button is last now, and the panel button before it.
  viewer.click(PANEL_X, 20.0F);
  CHECK(viewer.first<OverlayToggled>() != nullptr);
  CHECK(viewer.first<PanelToggled>() == nullptr);
  viewer.sent.clear();
  viewer.click(PANEL_X - 34.0F, 20.0F);
  CHECK(viewer.first<PanelToggled>() != nullptr);
}

TEST_CASE("MirrorView: the overlay sees the mouse first, and can keep it") {
  Viewer viewer(true);
  viewer.state() = running();
  viewer.frames(2U);
  const float x = WIDTH / 2.0F;
  const float y = AREA_TOP + AREA_HEIGHT / 2.0F;
  viewer.click(x, y);
  // Not kept: the device gets the touch, and the overlay saw it first.
  CHECK(viewer.first<Pointer>() != nullptr);
  bool pressed = false;
  for (const OverlayPointer& event : viewer.overlay.pointers) {
    pressed = pressed || event.kind == OVERLAY_INPUT_PRESS;
  }
  CHECK(pressed);
  viewer.sent.clear();
  viewer.overlay.takes = true;
  viewer.click(x, y);
  CHECK(viewer.first<Pointer>() == nullptr);
  const OverlayPointer& last = viewer.overlay.pointers.back();
  CHECK(last.kind == OVERLAY_INPUT_RELEASE);
  CHECK(last.at.x == x);
  CHECK(last.picture.width > 0.0F);
}

TEST_CASE("MirrorView: Esc goes to the overlay first") {
  Viewer viewer(true);
  viewer.state() = running();
  viewer.frames(2U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  viewer.frames(1U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
  viewer.frames(1U);
  CHECK(viewer.overlay.escapes == 1U);
}

}  // namespace iv::scrcpy
