// The widget drawn by Dear ImGui without a window, in a child area that is
// not the whole window, as the integrated view gives it.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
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

}  // namespace

TEST_CASE(
    "ScrcpyWidgetView: the picture stays inside the child area it is given") {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
  io.DisplaySize = ImVec2(WIDTH, HEIGHT);
  const FontFiles files;
  const auto fonts = ui::Fonts::load(files.data());
  REQUIRE(fonts.has_value());
  ui::Look look;
  look.fonts = *fonts;

  FakeScreen screen;
  ScrcpyWidgetView view(screen);
  MirrorState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
  state.chosen = "R1";
  state.phase = MirrorRunning{"Tablet"};
  state.videoWidth = 800U;
  state.videoHeight = 1600U;
  std::vector<MirrorMsg> sent;
  const mvu::Dispatch<MirrorMsg> dispatch(
      [&sent](MirrorMsg i_msg) { sent.push_back(std::move(i_msg)); });
  for (uint32_t i = 0U; i < 4U; ++i) {
    io.DeltaTime = 1.0F / 60.0F;
    ImGui::NewFrame();
    ui::Theme::apply(look.theme);
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::PopStyleVar();
    ImGui::BeginChild("widget", ImVec2(0.0F, CHILD_HEIGHT));
    view.draw(state, look, dispatch);
    ImGui::EndChild();
    ImGui::End();
    ImGui::EndFrame();
  }
  CHECK(screen.drawn > 0U);
  CHECK(screen.lastRect.y + screen.lastRect.height <= CHILD_HEIGHT + 1.0F);
  CHECK(screen.lastRect.y >= 40.0F);  // under the toolbar
  ImGui::DestroyContext();
}

}  // namespace iv::scrcpy
