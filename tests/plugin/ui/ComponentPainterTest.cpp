// The painter of the pages, drawn by Dear ImGui with no window of the system.

#include <imgui.h>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/plugin/ui/ComponentPainter.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::plugin {
namespace {

constexpr float WIDTH = 800.0F;
constexpr float HEIGHT = 600.0F;
// Each control of the tests is this high, and the column has no gap.
constexpr float LINE = 24.0F;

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

template <typename Node>
std::shared_ptr<Component> make(Node i_node) {
  auto component = std::make_shared<Component>();
  component->node = std::move(i_node);
  return component;
}

// A Checkbox, Switch or Button with a text.
template <typename Node>
std::shared_ptr<Component> labeled(std::string i_text) {
  Node node;
  node.text = std::move(i_text);
  return make(std::move(node));
}

class Screen {
 public:
  Screen() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load(m_fontFiles.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    root.node = Column{.gap = 0.0F};
  }
  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;
  ~Screen() { ImGui::DestroyContext(); }

  std::shared_ptr<Component> add(std::shared_ptr<Component> i_child) {
    root.children.push_back(i_child);
    return i_child;
  }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
      ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
      ImGui::Begin("page", nullptr, ImGuiWindowFlags_NoDecoration);
      for (ComponentEvent& event :
           ComponentPainter::draw(root, m_look, enabled, memory)) {
        events.push_back(std::move(event));
      }
      ImGui::End();
      ImGui::PopStyleVar();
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

  Component root;
  bool enabled = true;
  ComponentPainterMemory memory;
  std::vector<ComponentEvent> events;

 private:
  FontFiles m_fontFiles;
  ui::Look m_look;
};

}  // namespace

TEST_CASE("ComponentPainter: a click changes the value and gives an event") {
  Screen screen;
  const auto check = screen.add(labeled<Checkbox>("c"));
  const auto toggle = screen.add(labeled<Switch>("s"));
  screen.frames(2U);
  screen.click(6.0F, LINE * 0.5F);
  CHECK(std::get<Checkbox>(check->node).value);
  REQUIRE(screen.events.size() == 1U);
  CHECK(screen.events[0].component == check);
  CHECK(screen.events[0].kind == COMPONENT_EVENT_KIND_CHANGED);
  CHECK(screen.events[0].value == ComponentValue{true});
  screen.click(10.0F, LINE * 1.5F);
  CHECK(std::get<Switch>(toggle->node).value);
  REQUIRE(screen.events.size() == 2U);
  CHECK(screen.events[1].component == toggle);
}

TEST_CASE("ComponentPainter: a button gives a press and a release") {
  Screen screen;
  const auto button = screen.add(labeled<Button>("Go"));
  screen.frames(2U);
  screen.click(10.0F, LINE * 0.5F);
  REQUIRE(screen.events.size() == 2U);
  CHECK(screen.events[0].kind == COMPONENT_EVENT_KIND_PRESSED);
  CHECK(screen.events[1].kind == COMPONENT_EVENT_KIND_RELEASED);
  CHECK(screen.events[1].component == button);
}

TEST_CASE("ComponentPainter: a list row tells one press from two") {
  Screen screen;
  const auto row = screen.add(labeled<ListRow>("row"));
  screen.frames(2U);
  screen.click(40.0F, LINE * 0.5F);
  REQUIRE(screen.events.size() == 1U);
  CHECK(screen.events[0].kind == COMPONENT_EVENT_KIND_PRESSED);
  screen.click(40.0F, LINE * 0.5F);
  const auto doubles = std::ranges::count_if(
      screen.events, [&row](const ComponentEvent& i_event) {
        return i_event.component == row &&
               i_event.kind == COMPONENT_EVENT_KIND_DOUBLE_PRESSED;
      });
  CHECK(doubles == 1);
  CHECK(screen.events.size() == 3U);
}

TEST_CASE("ComponentPainter: a hidden component takes no room") {
  Screen screen;
  const auto hidden = labeled<Checkbox>("hidden");
  hidden->common.visible = false;
  screen.add(hidden);
  const auto shown = screen.add(labeled<Checkbox>("shown"));
  screen.frames(2U);
  screen.click(6.0F, LINE * 0.5F);
  CHECK(std::get<Checkbox>(shown->node).value);
  CHECK_FALSE(std::get<Checkbox>(hidden->node).value);
}

TEST_CASE("ComponentPainter: what is not enabled takes no input") {
  Screen screen;
  const auto off = labeled<Checkbox>("off");
  off->common.enabled = false;
  screen.add(off);
  screen.frames(2U);
  screen.click(6.0F, LINE * 0.5F);
  CHECK(screen.events.empty());
  CHECK_FALSE(std::get<Checkbox>(off->node).value);
  // A tree that is not enabled.
  screen.root.children.clear();
  const auto on = screen.add(labeled<Checkbox>("on"));
  screen.enabled = false;
  screen.frames(2U);
  screen.click(6.0F, LINE * 0.5F);
  CHECK(screen.events.empty());
  CHECK_FALSE(std::get<Checkbox>(on->node).value);
}

TEST_CASE("ComponentPainter: a tab bar shows the chosen child") {
  Screen screen;
  Tabs bar;
  bar.titles = {"A", "B"};
  const auto tabs = make(std::move(bar));
  const auto first = labeled<Checkbox>("first");
  const auto second = labeled<Checkbox>("second");
  tabs->children = {first, second};
  screen.add(tabs);
  screen.frames(2U);
  // A click on the second title.
  screen.click(60.0F, LINE * 0.5F);
  CHECK(std::get<Tabs>(tabs->node).value == 1U);
  REQUIRE_FALSE(screen.events.empty());
  CHECK(screen.events.back().value == ComponentValue{int64_t{2}});
}

}  // namespace iv::plugin
