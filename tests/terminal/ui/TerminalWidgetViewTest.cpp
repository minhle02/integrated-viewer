// The widget drawn by Dear ImGui without a window, in a child area that is
// not the whole window, as the integrated view gives it, with the fonts of the
// desktop app and given mouse and key events. The places clicked are those of
// this layout: a child area that fills a window of 1000 x 700, a toolbar 40
// high, and the quick bar at the bottom of the area.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "iv/platform/MappedFile.h"
#include "iv/terminal/ui/TerminalWidgetView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::terminal {
namespace {

constexpr float WIDTH = 1000.0F;
constexpr float HEIGHT = 700.0F;
constexpr float TOOLBAR = 40.0F;
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;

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

std::span<const std::byte> bytesOf(const std::string& i_text) {
  return std::as_bytes(std::span(i_text));
}

// The widget in a child area that fills the window, with the window as large
// as the display.
class Rig {
 public:
  Rig()
      : m_feed(FEED_LIMIT),
        m_screen(m_feed,
                 {.setClipboard =
                      [this](const std::string& i_text) { clipboard = i_text; },
                  .redrawWithin = [](const uint32_t /*i_milliseconds*/) {},
                  .wake = [] {},
                  .menuPaste = true}),
        m_view(m_screen) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigMacOSXBehaviors = false;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    const auto fonts = ui::Fonts::load(m_fontFiles.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    frames(3U);
  }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;
  ~Rig() { ImGui::DestroyContext(); }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGuiIO& io = ImGui::GetIO();
      io.DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
      ImGui::SetNextWindowSize(io.DisplaySize);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
      ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration);
      ImGui::PopStyleVar();
      ImGui::BeginChild("widget", ImVec2(0.0F, 0.0F));
      m_view.draw(m_state, m_look,
                  mvu::Dispatch<TerminalMsg>([this](TerminalMsg i_msg) {
                    sent.push_back(std::move(i_msg));
                  }));
      ImGui::EndChild();
      ImGui::End();
      ImGui::EndFrame();
    }
  }

  void press(const float i_x, const float i_y) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_x, i_y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
  }

  void release() {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(2U);
  }

  void click(const float i_x, const float i_y) {
    press(i_x, i_y);
    release();
  }

  void key(const ImGuiKey i_key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(i_key, true);
    frames(2U);
    io.AddKeyEvent(i_key, false);
    frames(2U);
  }

  void running() {
    m_state.phase = ShellRunning{};
    m_state.chosen = "emulator-5554";
    frames(2U);
  }

  // The bytes of every Typed message so far.
  std::string typed() const {
    std::string all;
    for (const TerminalMsg& msg : sent) {
      if (const auto* const found = std::get_if<Typed>(&msg)) {
        all += found->bytes;
      }
    }
    return all;
  }

  template <class T>
  const T* first() const {
    for (const TerminalMsg& msg : sent) {
      if (const T* const found = std::get_if<T>(&msg)) {
        return found;
      }
    }
    return nullptr;
  }

  TerminalState& state() { return m_state; }
  Feed& feed() { return m_feed; }
  ScreenView& screen() { return m_screen; }

  std::vector<TerminalMsg> sent;
  std::string clipboard;

 private:
  FontFiles m_fontFiles;
  Feed m_feed;
  ScreenView m_screen;
  TerminalWidgetView m_view;
  TerminalState m_state;
  ui::Look m_look;
};

QuickGroup systemGroup() {
  QuickGroup group;
  group.id = 1U;
  group.name = "System";
  group.color = ui::UserColor{ui::USER_HUE_GREEN};
  group.commands.push_back({2U, "ls", "ls -l\n"});
  return group;
}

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
  for (uint32_t step = 0U; step < 29U && sent.empty(); ++step) {
    const float x = 110.0F + 10.0F * static_cast<float>(step);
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

TEST_CASE("TerminalWidgetView: the screen tells the app its size, once",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  const ScreenSized* const sized = rig.first<ScreenSized>();
  REQUIRE(sized != nullptr);
  CHECK(sized->cols > 80U);
  CHECK(sized->rows > 24U);
  size_t count = 0U;
  for (const TerminalMsg& msg : rig.sent) {
    count += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  rig.frames(5U);
  size_t later = 0U;
  for (const TerminalMsg& msg : rig.sent) {
    later += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  CHECK(later == count);
}

TEST_CASE(
    "TerminalWidgetView: a smaller area changes the grid after a pause, and "
    "tells the shell the grid",
    "[terminal][ui]") {
  Rig rig;
  rig.running();
  const CellSize before = rig.screen().size();
  size_t sizes = 0U;
  for (const TerminalMsg& msg : rig.sent) {
    sizes += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  ImGui::GetIO().DisplaySize = ImVec2(WIDTH - 300.0F, HEIGHT);
  rig.frames(3U);  // 50 ms: too soon
  CHECK(rig.screen().size() == before);
  rig.frames(12U);  // 250 ms
  const CellSize after = rig.screen().size();
  CHECK(after.cols < before.cols);
  const ScreenSized* last = nullptr;
  size_t later = 0U;
  for (const TerminalMsg& msg : rig.sent) {
    if (const auto* const sized = std::get_if<ScreenSized>(&msg)) {
      last = sized;
      ++later;
    }
  }
  REQUIRE(last != nullptr);
  CHECK(later == sizes + 1U);
  CHECK(last->cols == after.cols);
  CHECK(last->rows == after.rows);
}

TEST_CASE(
    "TerminalWidgetView: an idle terminal draws the empty state, not the "
    "screen",
    "[terminal][ui]") {
  Rig rig;
  CHECK(rig.screen().blank());
  CHECK(rig.first<ScreenSized>() == nullptr);
}

TEST_CASE("TerminalWidgetView: output of the feed shows on the screen",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  const std::string text = "hello\r\nworld";
  rig.feed().push(0U, bytesOf(text));
  rig.frames(2U);
  CHECK(rig.screen().rowText(0) == "hello");
  CHECK(rig.screen().rowText(1) == "world");
  CHECK_FALSE(rig.screen().blank());
}

TEST_CASE(
    "TerminalWidgetView: typing goes to the shell once the screen has the "
    "focus",
    "[terminal][ui]") {
  Rig rig;
  rig.running();
  rig.click(500.0F, 300.0F);
  CHECK(rig.screen().focused());
  ImGui::GetIO().AddInputCharacter('a');
  rig.frames(2U);
  rig.key(ImGuiKey_Enter);
  CHECK(rig.typed() == "a\r");
}

TEST_CASE("TerminalWidgetView: Ctrl and a letter is a control code",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  rig.click(500.0F, 300.0F);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  rig.key(ImGuiKey_C);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  rig.frames(2U);
  CHECK(rig.typed() == "\x03");
}

TEST_CASE("TerminalWidgetView: nothing goes to a shell that does not run",
          "[terminal][ui]") {
  Rig rig;
  rig.click(500.0F, 300.0F);
  ImGui::GetIO().AddInputCharacter('a');
  rig.frames(2U);
  CHECK(rig.typed().empty());
}

TEST_CASE("TerminalWidgetView: a drag selects and Ctrl+Shift+C copies",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  const std::string text = "hello world";
  rig.feed().push(0U, bytesOf(text));
  rig.frames(2U);
  rig.press(10.0F, TOOLBAR + 14.0F);
  ImGui::GetIO().AddMousePosEvent(44.0F, TOOLBAR + 14.0F);
  rig.frames(2U);
  rig.release();
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  io.AddKeyEvent(ImGuiMod_Shift, true);
  rig.key(ImGuiKey_C);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  io.AddKeyEvent(ImGuiMod_Shift, false);
  rig.frames(2U);
  CHECK(rig.clipboard == "hello");
  CHECK(rig.typed().empty());
}

TEST_CASE("TerminalWidgetView: a quick bar with no group says how to add one",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  // The pencil opens the dialog.
  rig.click(20.0F, HEIGHT - 18.0F);
  CHECK(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId));
}

TEST_CASE("TerminalWidgetView: a tab opens and a quick command is pressed",
          "[terminal][ui]") {
  Rig rig;
  rig.running();
  rig.state().groups.push_back(systemGroup());
  rig.state().openGroups.push_back(1U);
  rig.frames(2U);
  // One open group of one line: the bar is 65 high, at the bottom of the area.
  const float top = HEIGHT - 65.0F;
  rig.click(65.0F, top + 18.0F);
  const auto* const toggled = rig.first<TabToggled>();
  REQUIRE(toggled != nullptr);
  CHECK(toggled->group == 1U);
  rig.click(80.0F, top + 44.0F);
  const auto* const pressed = rig.first<QuickPressed>();
  REQUIRE(pressed != nullptr);
  CHECK(pressed->group == 1U);
  CHECK(pressed->command == 2U);
}

}  // namespace iv::terminal
