// The widget drawn by Dear ImGui without a window, in a child area that is
// not the whole window, as the integrated view gives it, with the fonts of the
// desktop app and given mouse events. The places clicked are those of this
// layout: a child area of 900 x 400 at the corner of the window, and a toolbar
// 40 high.

#include <imgui.h>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"

namespace iv::scrcpy {
namespace {

constexpr float WIDTH = 900.0F;
constexpr float HEIGHT = 700.0F;
constexpr float CHILD_HEIGHT = 400.0F;
// The area of the picture: under the toolbar, to the bottom of the child area.
constexpr float AREA_TOP = 40.0F;
constexpr float AREA_HEIGHT = CHILD_HEIGHT - AREA_TOP;
// The toolbar: the title, the display, then the action. Each control has 8
// before it, but the title, which has 12.
constexpr float DISPLAY_WIDTH = 220.0F;
constexpr float ACTION_WIDTH = 72.0F;
// The keyboard button is the last of the toolbar, 8 from the edge. The panel
// button and the overlay button are before it, 34 apart.
constexpr float KEYBOARD_X = WIDTH - 8.0F - 15.0F;
constexpr float BUTTON_STEP = 34.0F;
// The swipe button goes in the middle of the toolbar.
constexpr float SWIPE_X = WIDTH / 2.0F;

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
  void draw(const Rect& i_rect) override {
    ++drawn;
    lastRect = i_rect;
  }
  void hide() override { ++hidden; }

  uint32_t drawn = 0U;
  uint32_t hidden = 0U;
  Rect lastRect;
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

// The widget of a running mirror of a portrait video, in a child area that
// is wide, so that the picture has bars at its sides.
class Rig {
 public:
  explicit Rig(const bool i_withOverlay = false)
      : m_view(screen, i_withOverlay ? &overlay : nullptr) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load(m_files.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    state = running();
  }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;
  ~Rig() { ImGui::DestroyContext(); }

  void frames(const uint32_t i_count, const Align i_align = ALIGN_CENTER) {
    const mvu::Dispatch<MirrorMsg> dispatch(
        [this](MirrorMsg i_msg) { sent.push_back(std::move(i_msg)); });
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
      ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
      ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration);
      ImGui::PopStyleVar();
      ImGui::BeginChild("widget", ImVec2(0.0F, CHILD_HEIGHT));
      m_view.draw(state, m_look, dispatch, i_align);
      ImGui::EndChild();
      ImGui::End();
      ImGui::EndFrame();
    }
  }

  // A press and a release at the point, with the alignment.
  void click(const float i_x, const float i_y,
             const Align i_align = ALIGN_CENTER) {
    ImGui::GetIO().AddMousePosEvent(i_x, i_y);
    frames(2U, i_align);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U, i_align);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U, i_align);
  }

  // The touches that started. A release goes out for any press, and the
  // update drops one with no touch before it.
  size_t presses() const {
    return static_cast<size_t>(
        std::ranges::count_if(sent, [](const MirrorMsg& i_msg) {
          const auto* const pointer = std::get_if<Pointer>(&i_msg);
          return pointer != nullptr && pointer->action == TOUCH_ACTION_DOWN;
        }));
  }

  // The left edge of the action button: the toolbar's padding, the title, and
  // the display drop-down, each with its gap.
  float actionX() const {
    return 8.0F +
           ui::Text::width({.text = "Scrcpy", .kind = ui::TEXT_KIND_DIM},
                           m_look) +
           12.0F + DISPLAY_WIDTH + 8.0F;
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

  FakeScreen screen;
  FakeOverlay overlay;
  MirrorState state;
  std::vector<MirrorMsg> sent;

 private:
  FontFiles m_files;
  ui::Look m_look;
  ScrcpyWidgetView m_view{screen};
};

}  // namespace

TEST_CASE(
    "ScrcpyWidgetView: the picture stays inside the child area it is given") {
  Rig rig;
  rig.frames(4U);
  CHECK(rig.screen.drawn > 0U);
  CHECK(rig.screen.lastRect.y + rig.screen.lastRect.height <=
        CHILD_HEIGHT + 1.0F);
  CHECK(rig.screen.lastRect.y >= 40.0F);  // under the toolbar
}

TEST_CASE("ScrcpyWidgetView: the alignment puts the picture across its area") {
  Rig rig;
  rig.frames(4U, ALIGN_LEFT);
  const Rect left = rig.screen.lastRect;
  rig.frames(2U, ALIGN_CENTER);
  const Rect center = rig.screen.lastRect;
  rig.frames(2U, ALIGN_RIGHT);
  const Rect right = rig.screen.lastRect;
  CHECK(left.x == Catch::Approx(0.0F).margin(0.5));
  CHECK(center.x > left.x + 100.0F);
  CHECK(right.x + right.width == Catch::Approx(WIDTH).margin(0.5));
  CHECK(right.y == Catch::Approx(left.y));
  CHECK(right.width == Catch::Approx(left.width));
}

TEST_CASE("ScrcpyWidgetView: a press on the bar at the left touches nothing") {
  Rig rig;
  rig.frames(4U, ALIGN_RIGHT);
  const Rect picture = rig.screen.lastRect;
  const float middle = picture.y + picture.height / 2.0F;
  // In the middle of the area: the picture would be there if it were centered.
  rig.click(WIDTH / 2.0F, middle, ALIGN_RIGHT);
  CHECK(rig.presses() == 0U);
  rig.click(picture.x + picture.width / 2.0F, middle, ALIGN_RIGHT);
  CHECK(rig.presses() == 1U);
}

TEST_CASE(
    "ScrcpyWidgetView: every phase draws, with a picture only when there is a "
    "size") {
  Rig rig;
  rig.state = MirrorState{};
  rig.frames(3U);
  CHECK(rig.screen.drawn == 0U);
  CHECK(rig.screen.hidden > 0U);

  rig.state.devices = {{"R1", ports::DEVICE_STATUS_READY},
                       {"R2", ports::DEVICE_STATUS_UNAUTHORIZED}};
  rig.frames(2U);
  rig.state.chosen = "R1";
  rig.state.phase = MirrorPushing{};
  rig.frames(2U);
  rig.state.phase = MirrorStarting{};
  rig.frames(2U);
  rig.state.phase = MirrorJoining{};
  rig.frames(2U);
  CHECK(rig.screen.drawn == 0U);

  rig.state = running();
  rig.frames(2U);
  CHECK(rig.screen.drawn > 0U);

  // A mirror that stopped shows no picture, with or without an error.
  const uint32_t drawn = rig.screen.drawn;
  const uint32_t hidden = rig.screen.hidden;
  rig.state.phase = MirrorStopped{base::Error{base::ERROR_CODE_IO, "gone"}};
  rig.frames(2U);
  rig.state.phase = MirrorStopped{};
  rig.frames(2U);
  CHECK(rig.screen.drawn == drawn);
  CHECK(rig.screen.hidden == hidden + 4U);

  rig.state = MirrorState{};
  rig.state.devicesError = base::Error{base::ERROR_CODE_IO, "no adb"};
  rig.frames(2U);
  rig.state.phase = MirrorStopped{base::Error{base::ERROR_CODE_IO, "x"}};
  rig.frames(2U);
}

TEST_CASE("ScrcpyWidgetView: the picture keeps the shape of the video") {
  Rig rig;
  rig.frames(4U);
  const Rect rect = rig.screen.lastRect;
  CHECK(rect.height == AREA_HEIGHT);
  CHECK(rect.width * 2.0F == rect.height);
  CHECK(rect.x == (WIDTH - rect.width) / 2.0F);
  CHECK(rect.y == AREA_TOP);
}

TEST_CASE(
    "ScrcpyWidgetView: a press on the picture, a drag and a release are a "
    "touch") {
  Rig rig;
  rig.frames(4U);
  ImGuiIO& io = ImGui::GetIO();
  const float middleX = WIDTH / 2.0F;
  const float middleY = AREA_TOP + AREA_HEIGHT / 2.0F;
  io.AddMousePosEvent(middleX, middleY);
  rig.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  rig.frames(2U);
  // Off the picture, to the left: the touch goes on at the edge.
  io.AddMousePosEvent(10.0F, middleY);
  rig.frames(2U);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  rig.frames(2U);

  const Pointer* const down = rig.first<Pointer>();
  REQUIRE(down != nullptr);
  CHECK(down->action == TOUCH_ACTION_DOWN);
  CHECK(down->x >= 399U);
  CHECK(down->x <= 400U);
  bool moved = false;
  const Pointer* up = nullptr;
  for (const MirrorMsg& msg : rig.sent) {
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

TEST_CASE("ScrcpyWidgetView: a press on a bar starts no touch") {
  Rig rig;
  rig.frames(4U);
  rig.click(100.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  for (const MirrorMsg& msg : rig.sent) {
    if (const auto* const pointer = std::get_if<Pointer>(&msg)) {
      CHECK(pointer->action != TOUCH_ACTION_DOWN);
    }
  }
}

TEST_CASE("ScrcpyWidgetView: the wheel over the picture is sent") {
  Rig rig;
  rig.frames(4U);
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  rig.frames(2U);
  io.AddMouseWheelEvent(0.0F, 1.0F);
  rig.frames(2U);
  const Wheel* const wheel = rig.first<Wheel>();
  REQUIRE(wheel != nullptr);
  CHECK(wheel->dy == 1.0F);
}

TEST_CASE(
    "ScrcpyWidgetView: typed text goes to the device while the screen has the "
    "focus") {
  Rig rig;
  rig.frames(4U);
  rig.click(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  rig.sent.clear();
  ImGui::GetIO().AddInputCharacter('h');
  rig.frames(2U);
  const TextTyped* const text = rig.first<TextTyped>();
  REQUIRE(text != nullptr);
  CHECK(text->utf8 == "h");

  rig.state.keyboardOn = false;
  rig.sent.clear();
  ImGui::GetIO().AddInputCharacter('i');
  rig.frames(2U);
  CHECK(rig.first<TextTyped>() == nullptr);
}

TEST_CASE(
    "ScrcpyWidgetView: the screen turns text input on while it has the "
    "focus") {
  Rig rig;
  rig.frames(4U);
  CHECK_FALSE(ImGui::GetIO().WantTextInput);
  rig.click(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  rig.frames(2U);
  CHECK(ImGui::GetIO().WantTextInput);

  rig.state.keyboardOn = false;
  rig.frames(2U);
  CHECK_FALSE(ImGui::GetIO().WantTextInput);
}

TEST_CASE("ScrcpyWidgetView: Stop is a button while a mirror runs") {
  Rig rig;
  rig.frames(4U);
  rig.click(rig.actionX() + ACTION_WIDTH / 2.0F, 20.0F);
  CHECK(rig.first<StopPressed>() != nullptr);
}

TEST_CASE("ScrcpyWidgetView: Start is a button when a ready device is chosen") {
  Rig rig;
  rig.state = MirrorState{};
  rig.state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
  rig.state.chosen = "R1";
  rig.frames(4U);
  rig.click(rig.actionX() + ACTION_WIDTH / 2.0F, 20.0F);
  CHECK(rig.first<StartPressed>() != nullptr);
}

TEST_CASE(
    "ScrcpyWidgetView: Retry is a button when the devices cannot be known") {
  Rig rig;
  rig.state = MirrorState{};
  rig.state.devicesError = base::Error{base::ERROR_CODE_IO, "no adb"};
  rig.frames(4U);
  rig.click(rig.actionX() + ACTION_WIDTH / 2.0F, 20.0F);
  CHECK(rig.first<RetryPressed>() != nullptr);
}

TEST_CASE("ScrcpyWidgetView: the keyboard button is the last of the toolbar") {
  Rig rig;
  rig.frames(4U);
  rig.click(KEYBOARD_X, 20.0F);
  CHECK(rig.first<KeyboardToggled>() != nullptr);
  // No button is left of it, in the place of the old keys of the device.
  rig.sent.clear();
  rig.click(KEYBOARD_X - BUTTON_STEP, 20.0F);
  CHECK(rig.sent.empty());
}

TEST_CASE("ScrcpyWidgetView: no overlay, no panel button") {
  Rig rig;
  rig.frames(4U);
  rig.click(KEYBOARD_X, 20.0F);
  CHECK(rig.first<PanelToggled>() == nullptr);
  CHECK(rig.overlay.drawn == 0U);
}

TEST_CASE("ScrcpyWidgetView: the panel button sends PanelToggled") {
  Rig rig(true);
  rig.frames(4U);
  rig.click(KEYBOARD_X, 20.0F);
  CHECK(rig.first<PanelToggled>() != nullptr);
  // The keyboard button is just before it.
  rig.sent.clear();
  rig.click(KEYBOARD_X - BUTTON_STEP, 20.0F);
  CHECK(rig.first<KeyboardToggled>() != nullptr);
}

TEST_CASE(
    "ScrcpyWidgetView: the swipe button sends SwipeToggled while mirroring") {
  Rig rig;
  rig.frames(4U);
  rig.click(SWIPE_X, 20.0F);
  CHECK(rig.first<SwipeToggled>() != nullptr);
}

TEST_CASE("ScrcpyWidgetView: the swipe button does nothing before a mirror") {
  Rig idle;
  idle.state = MirrorState{};
  idle.state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
  idle.frames(4U);
  idle.click(SWIPE_X, 20.0F);
  CHECK(idle.first<SwipeToggled>() == nullptr);
}

TEST_CASE(
    "ScrcpyWidgetView: the mouse is a hand over the picture while a swipe is "
    "asked for") {
  Rig rig;
  ImGui::GetIO().AddMousePosEvent(WIDTH / 2.0F, AREA_TOP + AREA_HEIGHT / 2.0F);
  rig.frames(4U);
  CHECK(ImGui::GetMouseCursor() != ImGuiMouseCursor_Hand);
  rig.state.swipeArmed = true;
  rig.frames(1U);
  CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
}

TEST_CASE(
    "ScrcpyWidgetView: the overlay is drawn over the area in each frame") {
  Rig rig(true);
  rig.frames(4U);
  CHECK(rig.overlay.drawn > 0U);
  CHECK_FALSE(rig.overlay.lastPanelOpen);
  // The display is listed wide, and the picture is tall: turned as it is.
  CHECK(rig.overlay.lastDisplay == VideoSize{1200U, 1920U});
  rig.state.panelOpen = true;
  rig.frames(2U);
  CHECK(rig.overlay.lastPanelOpen);
  CHECK(rig.overlay.lastEnabled);
  CHECK(rig.overlay.lastBounds.x == 0.0F);
  CHECK(rig.overlay.lastBounds.y == AREA_TOP);
  CHECK(rig.overlay.lastBounds.width == WIDTH);
  CHECK(rig.overlay.lastBounds.height == AREA_HEIGHT);
  rig.state.phase = MirrorStopped{};
  rig.frames(2U);
  CHECK_FALSE(rig.overlay.lastEnabled);
}

TEST_CASE("ScrcpyWidgetView: the overlay button shows when a plugin can draw") {
  Rig rig(true);
  rig.overlay.layers = true;
  rig.frames(4U);
  // The overlay button is last now, and the panel button before it.
  rig.click(KEYBOARD_X, 20.0F);
  CHECK(rig.first<OverlayToggled>() != nullptr);
  CHECK(rig.first<PanelToggled>() == nullptr);
  rig.sent.clear();
  rig.click(KEYBOARD_X - BUTTON_STEP, 20.0F);
  CHECK(rig.first<PanelToggled>() != nullptr);
}

TEST_CASE(
    "ScrcpyWidgetView: the overlay sees the mouse first, and can keep it") {
  Rig rig(true);
  rig.frames(4U);
  const float x = WIDTH / 2.0F;
  const float y = AREA_TOP + AREA_HEIGHT / 2.0F;
  rig.click(x, y);
  // Not kept: the device gets the touch, and the overlay saw it first.
  CHECK(rig.first<Pointer>() != nullptr);
  bool pressed = false;
  for (const OverlayPointer& event : rig.overlay.pointers) {
    pressed = pressed || event.kind == OVERLAY_INPUT_PRESS;
  }
  CHECK(pressed);
  rig.sent.clear();
  rig.overlay.takes = true;
  rig.click(x, y);
  CHECK(rig.first<Pointer>() == nullptr);
  const OverlayPointer& last = rig.overlay.pointers.back();
  CHECK(last.kind == OVERLAY_INPUT_RELEASE);
  CHECK(last.at.x == x);
  CHECK(last.picture.width > 0.0F);
}

TEST_CASE("ScrcpyWidgetView: Esc goes to the overlay first") {
  Rig rig(true);
  rig.frames(4U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  rig.frames(1U);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
  rig.frames(1U);
  CHECK(rig.overlay.escapes == 1U);
}

}  // namespace iv::scrcpy
