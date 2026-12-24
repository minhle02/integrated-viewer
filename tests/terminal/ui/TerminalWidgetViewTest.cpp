// The widget drawn by Dear ImGui without a window, in a child area that is
// not the whole window, as the integrated view gives it.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/terminal/ui/TerminalWidgetView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::terminal {
namespace {

constexpr float WIDTH = 900.0F;
constexpr float HEIGHT = 700.0F;
constexpr float TOOLBAR = 40.0F;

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

}  // namespace

TEST_CASE(
    "TerminalWidgetView: a click on Start in a child area starts the shell") {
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

  Feed feed(size_t{1024} * 1024U);
  ScreenView screen(feed, {.setClipboard = [](const std::string&) {},
                           .redrawWithin = [](const uint32_t) {},
                           .wake = [] {},
                           .menuPaste = true});
  TerminalWidgetView view(screen);
  TerminalState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY}};
  state.chosen = "R1";
  std::vector<TerminalMsg> sent;
  const mvu::Dispatch<TerminalMsg> dispatch(
      [&sent](TerminalMsg i_msg) { sent.push_back(std::move(i_msg)); });
  const auto frames = [&](const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      io.DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(look.theme);
      ImGui::SetNextWindowPos(ImVec2(100.0F, 50.0F));
      ImGui::SetNextWindowSize(ImVec2(500.0F, 400.0F));
      ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration);
      ImGui::BeginChild("widget", ImVec2(0.0F, 0.0F));
      view.draw(state, look, dispatch);
      ImGui::EndChild();
      ImGui::End();
      ImGui::EndFrame();
    }
  };
  frames(3U);
  // Start is the first button, after the title, in the toolbar of the child.
  for (float x = 110.0F; x < 400.0F && sent.empty(); x += 10.0F) {
    io.AddMousePosEvent(x, 50.0F + TOOLBAR / 2.0F);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U);
  }
  REQUIRE_FALSE(sent.empty());
  CHECK(std::holds_alternative<StartPressed>(sent[0]));
  ImGui::DestroyContext();
}

}  // namespace iv::terminal
