// The settings page drawn by Dear ImGui without a window, and given mouse
// events: which part the tree marks.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/settingspage/ui/SettingsPageView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::settingspage {
namespace {

constexpr float WIDTH = 1000.0F;
constexpr float HEIGHT = 500.0F;
// The middle of the first row of the tree, and from one row to the next.
constexpr float FIRST_ROW_Y = 77.0F;
constexpr float ROW_STEP = 30.0F;
constexpr float TREE_X = 100.0F;
constexpr float LIST_X = 800.0F;
constexpr float LIST_Y = 300.0F;

// The rows of the tree, from the top.
constexpr size_t ROW_APPEARANCE = 0U;
constexpr size_t ROW_EXTENSIONS = 3U;
constexpr size_t ROW_FIRST_PLUGIN = 4U;
constexpr size_t ROW_LAST_PLUGIN = 5U;

options::OptionPart part(const std::string& i_id, const size_t i_options) {
  options::OptionPart part{.id = i_id, .title = i_id, .entries = {}};
  for (size_t each = 0U; each < i_options; ++each) {
    part.entries.push_back(
        {.spec = {.key = "option" + std::to_string(each),
                  .title = "Option",
                  .description = {},
                  .kind = options::OPTION_KIND_INTEGER,
                  .fallback = int64_t{1},
                  .min = {},
                  .max = {},
                  .choices = {}},
         .read = [] { return options::OptionValue{int64_t{1}}; },
         .write = {},
         .reset = {}});
  }
  return part;
}

class Harness {
 public:
  Harness() {
    const std::filesystem::path folder =
        std::filesystem::path(IV_ASSET_DIR) / "fonts";
    for (const char* const name : {"Inter-Regular.ttf", "Inter-SemiBold.ttf",
                                   "JetBrainsMono-Regular.ttf",
                                   "JetBrainsMono-Bold.ttf", "lucide.ttf"}) {
      auto file = platform::MappedFile::open(folder / name);
      REQUIRE(file.has_value());
      m_files.push_back(std::move(*file));
    }
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load({m_files[0]->bytes(),
                                        m_files[1]->bytes(),
                                        m_files[2]->bytes(),
                                        m_files[3]->bytes(),
                                        m_files[4]->bytes(),
                                        {},
                                        {}});
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    frames(3U);
  }
  Harness(const Harness&) = delete;
  Harness& operator=(const Harness&) = delete;
  ~Harness() { ImGui::DestroyContext(); }

  void clickRow(const size_t i_row) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(TREE_X,
                        FIRST_ROW_Y + static_cast<float>(i_row) * ROW_STEP);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(5U);
  }

  void wheel(const float i_steps) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(LIST_X, LIST_Y);
    frames(2U);
    io.AddMouseWheelEvent(0.0F, i_steps);
    frames(5U);
  }

  const std::string& marked() const { return m_memory.marked; }
  float scroll() const { return m_memory.listScroll; }

 private:
  void frames(const uint32_t i_count) {
    for (uint32_t each = 0U; each < i_count; ++each) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
      ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
      ImGui::Begin("page", nullptr, ImGuiWindowFlags_NoDecoration);
      SettingsPageView::draw({.state = m_state,
                              .parts = m_parts,
                              .appParts = 2U,
                              .plugins = {},
                              .configuration = true},
                             m_look, m_memory, m_dispatch);
      ImGui::End();
      ImGui::PopStyleVar();
      ImGui::EndFrame();
    }
  }

  std::vector<std::unique_ptr<platform::MappedFile>> m_files;
  ui::Look m_look;
  SettingsPageState m_state;
  // The last two are of plugins. They are too short to come to the top.
  std::vector<options::OptionPart> m_parts{
      part("appearance", 6U), part("logcat", 6U), part("plugin-a", 1U),
      part("plugin-b", 1U)};
  SettingsPageMemory m_memory;
  mvu::Dispatch<SettingsPageMsg> m_dispatch{[](const SettingsPageMsg&) {}};
};

TEST_CASE("SettingsPageView: a click in the tree marks its part") {
  Harness page;
  CHECK(page.marked() == "appearance");
  page.clickRow(ROW_EXTENSIONS);
  CHECK(page.marked() == "extensions");
  CHECK(page.scroll() > 0.0F);
  // Both are at the end of the list, so the second click does not scroll.
  page.clickRow(ROW_LAST_PLUGIN);
  CHECK(page.marked() == "plugin-b");
  const float end = page.scroll();
  page.clickRow(ROW_FIRST_PLUGIN);
  CHECK(page.marked() == "plugin-a");
  CHECK(page.scroll() == end);
  page.clickRow(ROW_APPEARANCE);
  CHECK(page.marked() == "appearance");
}

TEST_CASE("SettingsPageView: a scroll marks the part at the top") {
  Harness page;
  page.clickRow(ROW_LAST_PLUGIN);
  REQUIRE(page.marked() == "plugin-b");
  page.wheel(100.0F);
  CHECK(page.scroll() == 0.0F);
  CHECK(page.marked() == "appearance");
  page.wheel(-100.0F);
  CHECK(page.scroll() > 0.0F);
  CHECK(page.marked() != "appearance");
}

}  // namespace
}  // namespace iv::settingspage
