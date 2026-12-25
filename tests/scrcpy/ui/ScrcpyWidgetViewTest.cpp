// The widget drawn by Dear ImGui without a window, in a child area that is
// not the whole window, as the integrated view gives it.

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
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::scrcpy {
namespace {

constexpr float WIDTH = 900.0F;
constexpr float HEIGHT = 700.0F;
constexpr float CHILD_HEIGHT = 400.0F;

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
  void draw(const Rect& i_rect, const bool /*i_dimmed*/) override {
    ++drawn;
    lastRect = i_rect;
  }
  void hide() override {}

  uint32_t drawn = 0U;
  Rect lastRect;
};

// The widget of a running mirror of a portrait video, in a child area that
// is wide, so that the picture has bars at its sides.
class Rig {
 public:
  Rig() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load(m_files.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
    state.chosen = "R1";
    state.phase = MirrorRunning{"Tablet"};
    state.videoWidth = 800U;
    state.videoHeight = 1600U;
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
  void click(const float i_x, const float i_y, const Align i_align) {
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

  FakeScreen screen;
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

}  // namespace iv::scrcpy
