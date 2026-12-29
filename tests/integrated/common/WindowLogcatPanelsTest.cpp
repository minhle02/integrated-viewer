// The tab of the logcat panels, drawn by Dear ImGui with no window of the
// system.
#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "MemoryKvBackend.h"
#include "PluginTestSupport.h"
#include "WindowLogcatPanels.h"
#include "iv/kvstorage/Store.h"
#include "iv/platform/MappedFile.h"
#include "iv/plugin/host/LogcatPanelSettings.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::apps {
namespace {

using Names = std::vector<std::string>;

constexpr float WIDTH = 260.0F;
// The middle of the drop-down, and of the titles under it while all are
// closed.
constexpr float SHOWN = 20.0F;
constexpr float FIRST = 52.0F;
constexpr float SECOND = 80.0F;
// The first line of the first section, while it is open.
constexpr float BODY = 92.0F;

class Rig {
 public:
  explicit Rig(const Names& i_panels) {
    for (const std::string& name : i_panels) {
      root.write(name + "/plugin.toml",
                 std::format("name = \"{0}\"\ntitle = \"{0}\"\nentry_point = "
                             "\"main.lua\"\nfiles = [\"main.lua\"]\n",
                             name));
      root.write(name + "/main.lua", PANEL);
    }
    // A clock that stands: a task never uses up its time in a frame.
    plugin::Limits limits;
    limits.clock = [] { return plugin::TimePoint(); };
    host = std::make_unique<plugin::PluginHost>(
        std::vector<std::filesystem::path>{root.path()}, limits);
    host->setAdbDeviceChannel(&device.adb());
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, 600.0F);
    const std::filesystem::path fonts =
        std::filesystem::path(IV_SOURCE_DIR) / "assets" / "fonts";
    for (const char* const name : {"Inter-Regular.ttf", "Inter-SemiBold.ttf",
                                   "JetBrainsMono-Regular.ttf",
                                   "JetBrainsMono-Bold.ttf", "lucide.ttf"}) {
      auto file = platform::MappedFile::open(fonts / name);
      REQUIRE(file.has_value());
      m_fonts.push_back(std::move(*file));
    }
    const auto loaded = ui::Fonts::load({m_fonts[0]->bytes(),
                                         m_fonts[1]->bytes(),
                                         m_fonts[2]->bytes(),
                                         m_fonts[3]->bytes(),
                                         m_fonts[4]->bytes(),
                                         {},
                                         {}});
    REQUIRE(loaded.has_value());
    m_look.fonts = *loaded;
    panels = std::make_unique<WindowLogcatPanels>(*host, &store);
  }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;
  ~Rig() { ImGui::DestroyContext(); }

  // A frame, with the tab in it or not. Whether the user asked for a reload.
  bool frame(const bool i_shown = true) {
    const bool reload = panels->newFrame();
    host->tick();
    ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
    ui::Theme::apply(m_look.theme);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::Begin("side", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::PopStyleVar();
    if (i_shown) {
      panels->draw(m_look);
    }
    ImGui::End();
    ImGui::Render();
    return reload;
  }
  // Whether a frame of the click asked for a reload.
  bool click(const float i_x, const float i_y) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_x, i_y);
    bool reload = frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    reload |= frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    reload |= frame();
    reload |= frame();
    return reload;
  }
  plugin::LogcatPanelChoice kept() const {
    return plugin::LogcatPanelSettings::read(&store);
  }

  static constexpr const char* PANEL = R"(plugin.registerLogcatPanel{
    build = function(panel)
      adbDeviceChannel.shell("build " .. plugin.name)
      panel:add(ui.Button{ text = "press", onPressed = function()
        adbDeviceChannel.shell("pressed " .. plugin.name) end })
    end,
    onOpen = function() adbDeviceChannel.shell("open " .. plugin.name) end })";

  plugin::TempFolder root;
  plugin::RecordingDevice device;
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  std::unique_ptr<plugin::PluginHost> host;
  std::unique_ptr<WindowLogcatPanels> panels;

 private:
  std::vector<std::unique_ptr<platform::MappedFile>> m_fonts;
  ui::Look m_look;
};

}  // namespace

TEST_CASE("WindowLogcatPanels: there is a tab only with a panel") {
  CHECK_FALSE(Rig({}).panels->isOffered());
  Rig rig({"a"});
  CHECK(rig.panels->isOffered());
  rig.host->setOff("a", true);
  CHECK_FALSE(rig.panels->isOffered());
}

TEST_CASE("WindowLogcatPanels: one panel starts open, and can be closed") {
  Rig rig({"a"});
  rig.frame();
  rig.frame();
  CHECK(rig.device.calls == Names{"shell build a", "shell open a"});
  // The component in the section takes a click.
  rig.click(30.0F, BODY);
  CHECK(rig.device.calls.back() == "shell pressed a");
  // It opens again when the tab shows again, but is built once.
  rig.frame(false);
  rig.frame();
  CHECK(rig.device.calls.back() == "shell open a");
  CHECK(rig.device.calls.size() == 4U);
  rig.click(60.0F, FIRST);
  CHECK(rig.kept().closed == Names{"a"});
  rig.frame(false);
  rig.frame();
  CHECK(rig.device.calls.size() == 4U);
}

TEST_CASE("WindowLogcatPanels: more panels start closed, and can be hidden") {
  Rig rig({"a", "b"});
  rig.frame();
  rig.frame();
  CHECK(rig.device.calls.empty());
  rig.click(60.0F, SECOND);
  CHECK(rig.device.calls == Names{"shell build b", "shell open b"});
  CHECK(rig.kept().open == Names{"b"});
  // The drop-down, then the check box of the first plugin.
  rig.click(60.0F, SHOWN);
  rig.click(60.0F, SHOWN + 32.0F);
  CHECK(rig.kept().hidden == Names{"a"});
}

TEST_CASE("WindowLogcatPanels: a plugin that fails can be loaded again") {
  Rig rig({"a"});
  rig.root.write("a/main.lua",
                 "plugin.registerLogcatPanel{ build = function() error('x') "
                 "end }");
  rig.host->reload();
  rig.frame();
  rig.frame();
  REQUIRE(rig.host->plugins().front()->error().has_value());
  CHECK(rig.panels->isOffered());
  bool reload = false;
  // The button is under the message, whose height is not fixed.
  for (uint32_t step = 0U; step < 20U && !reload; ++step) {
    reload = rig.click(30.0F, SECOND + 12.0F * static_cast<float>(step));
  }
  CHECK(reload);
}

}  // namespace iv::apps
