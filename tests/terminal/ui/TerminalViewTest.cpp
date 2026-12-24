// The view drawn by Dear ImGui without a window, with the fonts of the desktop
// app, and given mouse and key events. The places clicked are those of this
// layout: a window of 1000 x 700, a toolbar 40 high, a status line 22 high, and
// a quick bar under the screen.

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
#include "iv/terminal/ui/TerminalView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::terminal {
namespace {

constexpr float WIDTH = 1000.0F;
constexpr float HEIGHT = 700.0F;
constexpr float SCREEN_TOP = 40.0F;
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

class Viewer {
 public:
  Viewer()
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
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() { ImGui::DestroyContext(); }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ui::Theme::apply(m_look.theme);
      m_view.draw(m_state, m_look,
                  mvu::Dispatch<TerminalMsg>([this](TerminalMsg i_msg) {
                    sent.push_back(std::move(i_msg));
                  }));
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
  TerminalView m_view;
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

TEST_CASE("the screen tells the app its size, once", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  const ScreenSized* const sized = viewer.first<ScreenSized>();
  REQUIRE(sized != nullptr);
  CHECK(sized->cols > 80U);
  CHECK(sized->rows > 24U);
  size_t count = 0U;
  for (const TerminalMsg& msg : viewer.sent) {
    count += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  viewer.frames(5U);
  size_t later = 0U;
  for (const TerminalMsg& msg : viewer.sent) {
    later += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  CHECK(later == count);
}

TEST_CASE("a smaller window changes the grid after a pause, and tells the "
          "shell the grid",
          "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  const CellSize before = viewer.screen().size();
  size_t sizes = 0U;
  for (const TerminalMsg& msg : viewer.sent) {
    sizes += std::holds_alternative<ScreenSized>(msg) ? 1U : 0U;
  }
  ImGui::GetIO().DisplaySize = ImVec2(WIDTH - 300.0F, HEIGHT);
  viewer.frames(3U);  // 50 ms: too soon
  CHECK(viewer.screen().size() == before);
  viewer.frames(12U);  // 250 ms
  const CellSize after = viewer.screen().size();
  CHECK(after.cols < before.cols);
  const ScreenSized* last = nullptr;
  size_t later = 0U;
  for (const TerminalMsg& msg : viewer.sent) {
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

TEST_CASE("an idle terminal draws the empty state, not the screen",
          "[terminal][ui]") {
  Viewer viewer;
  CHECK(viewer.screen().blank());
  CHECK(viewer.first<ScreenSized>() == nullptr);
}

TEST_CASE("output of the feed shows on the screen", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  const std::string text = "hello\r\nworld";
  viewer.feed().push(0U, bytesOf(text));
  viewer.frames(2U);
  CHECK(viewer.screen().rowText(0) == "hello");
  CHECK(viewer.screen().rowText(1) == "world");
  CHECK_FALSE(viewer.screen().blank());
}

TEST_CASE("typing goes to the shell once the screen has the focus",
          "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  viewer.click(500.0F, 300.0F);
  CHECK(viewer.screen().focused());
  ImGui::GetIO().AddInputCharacter('a');
  viewer.frames(2U);
  viewer.key(ImGuiKey_Enter);
  CHECK(viewer.typed() == "a\r");
}

TEST_CASE("Ctrl and a letter is a control code", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  viewer.click(500.0F, 300.0F);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  viewer.key(ImGuiKey_C);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.frames(2U);
  CHECK(viewer.typed() == "\x03");
}

TEST_CASE("nothing goes to a shell that does not run", "[terminal][ui]") {
  Viewer viewer;
  viewer.click(500.0F, 300.0F);
  ImGui::GetIO().AddInputCharacter('a');
  viewer.frames(2U);
  CHECK(viewer.typed().empty());
}

TEST_CASE("a drag selects and Ctrl+Shift+C copies", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  const std::string text = "hello world";
  viewer.feed().push(0U, bytesOf(text));
  viewer.frames(2U);
  viewer.press(10.0F, SCREEN_TOP + 14.0F);
  ImGui::GetIO().AddMousePosEvent(44.0F, SCREEN_TOP + 14.0F);
  viewer.frames(2U);
  viewer.release();
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  io.AddKeyEvent(ImGuiMod_Shift, true);
  viewer.key(ImGuiKey_C);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  io.AddKeyEvent(ImGuiMod_Shift, false);
  viewer.frames(2U);
  CHECK(viewer.clipboard == "hello");
  CHECK(viewer.typed().empty());
}

TEST_CASE("a quick bar with no group says how to add one", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  // The pencil opens the dialog.
  viewer.click(20.0F, HEIGHT - 22.0F - 18.0F);
  CHECK(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId));
}

TEST_CASE("a tab opens and a quick command is pressed", "[terminal][ui]") {
  Viewer viewer;
  viewer.running();
  viewer.state().groups.push_back(systemGroup());
  viewer.state().openGroups.push_back(1U);
  viewer.frames(2U);
  // One open group of one line: the bar is 65 high, above the status line.
  const float top = HEIGHT - 22.0F - 65.0F;
  viewer.click(65.0F, top + 18.0F);
  const auto* const toggled = viewer.first<TabToggled>();
  REQUIRE(toggled != nullptr);
  CHECK(toggled->group == 1U);
  viewer.click(80.0F, top + 44.0F);
  const auto* const pressed = viewer.first<QuickPressed>();
  REQUIRE(pressed != nullptr);
  CHECK(pressed->group == 1U);
  CHECK(pressed->command == 2U);
}

}  // namespace iv::terminal
