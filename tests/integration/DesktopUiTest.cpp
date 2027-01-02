// The viewer as the user works it: its views drawn by Dear ImGui without a
// window, at the size and with the fonts of the desktop app, and given mouse
// and key events, over the real engine and real files. The places clicked are
// those of that layout.

#include <imgui.h>
#include <imgui_internal.h>  // where the open menu is

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "FakeDevices.h"
#include "HandOver.h"
#include "LogcatLink.h"
#include "MenuBarEffects.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/ForkTicket.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/search/SearchPattern.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/app/time/TimeUpdate.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/logcat/ui/FieldSuggester.h"
#include "iv/logcat/ui/LogcatWidgetView.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileRefs.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/FullWindow.h"
#include "iv/ui/TableSelect.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Tokens.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

struct Point {
  float x = 0.0F;
  float y = 0.0F;
};

// The top bar, in two rows and three groups: Open files; Start or Stop or
// Retry and pausing, with New window under them; and the time and quick
// filters with the levels, and the search under them. The menu bar of the app
// has the device and the theme.
constexpr Point OPEN_FILES{56.0F, 20.0F};
// With devices offered.
constexpr Point STREAM_ACTION{165.0F, 20.0F};
constexpr Point PAUSE{224.0F, 20.0F};
constexpr Point NEW_WINDOW{165.0F, 48.0F};
// Of the group of the filters, without devices offered, which is how most of
// the tests start: it begins at the left, and its right end stays where it is.
constexpr Point TIME_BUTTON{165.0F, 20.0F};
constexpr Point LEVEL_W{1384.0F, 20.0F};
constexpr Point TAG_FIELD{499.0F, 20.0F};
constexpr Point MESSAGE_FIELD{852.0F, 20.0F};
// The second row of the drop-down under the tag field: it opens 2 units under
// the field, and a row is 22 high.
constexpr float TAG_LEFT = 439.0F;
constexpr Point TAG_SECOND_ROW{TAG_LEFT + 40.0F, 69.0F};
constexpr Point SEARCH_FIELD{760.0F, 48.0F};
// The "Re" button, after the field and the case button.
constexpr Point REGEX_BUTTON{1415.0F, 48.0F};
// The filter panel, under the top bar and the tab bar of the side panel.
constexpr Point ADD_FILTER{230.0F, 144.0F};
constexpr Point APPLY_LIST{196.0F, 116.0F};
constexpr Point FIRST_CHECKBOX{31.0F, 168.0F};
// Under the header of the set and the words of an empty set.
constexpr Point QUICK_ROW_REMOVE{249.0F, 184.0F};
// The filter dialog.
constexpr Point DIALOG_NEGATIVE{658.0F, 370.0F};
constexpr Point DIALOG_TAG{719.0F, 562.0F};
constexpr Point DIALOG_COLOR_KIND{727.0F, 370.0F};
constexpr Point DIALOG_RED{556.0F, 402.0F};
constexpr Point DIALOG_MORE_COLORS{803.0F, 402.0F};
// In the menu of More colors: the first square, Red lightest.
constexpr Point MENU_RED_LIGHTEST{568.0F, 464.0F};
constexpr Point DIALOG_HIGHLIGHT{643.0F, 434.0F};
// Open files has Save under it.
constexpr Point SAVE_BUTTON{56.0F, 48.0F};
// The tables: the first row of the log, and of the search results.
constexpr Point FIRST_ROW{600.0F, 106.0F};
constexpr float ROW = 20.0F;
constexpr Point FIRST_RESULT{536.0F, 696.0F};
// The bookmark panel, and its first row: over the selected line, which takes
// 260 of the side panel, with its splitter of 4.
constexpr Point FIRST_BOOKMARK{120.0F, 458.0F};
constexpr Point FIRST_BOOKMARK_REMOVE{249.0F, 458.0F};
// Items of the row menu, from its top left. A group adds 9 for its line.
constexpr Point MENU_COPY{60.0F, 16.0F};
constexpr Point MENU_BOOKMARK{60.0F, 49.0F};
constexpr Point MENU_FROM_HERE{60.0F, 82.0F};
constexpr Point MENU_UP_TO_HERE{60.0F, 106.0F};
// In the panel under the time button, from its top left.
constexpr Point PANEL_TO_DAY{80.0F, 56.0F};
constexpr Point PANEL_FROM_CLOCK{240.0F, 24.0F};
constexpr Point PANEL_APPLY{30.0F, 120.0F};
constexpr Point PANEL_CLEAR{90.0F, 120.0F};
constexpr Point PANEL_RESET{148.0F, 120.0F};
// With more than one line, so no bookmark.
constexpr Point MENU_RANGE{60.0F, 49.0F};
constexpr Point MENU_FILE_NAMES{60.0F, 82.0F};
constexpr Point MENU_MORE_FIELDS{60.0F, 154.0F};
constexpr Point MENU_TAG_FILTER{60.0F, 187.0F};
// The sub-menu of More fields: its first item is level with More fields.
constexpr Point MENU_PIDS{420.0F, 178.0F};

constexpr uint32_t LINES = 600U;

// Lines alternate between two tags, and every third one is a warning.
class Log {
 public:
  // i_more goes at the end of each message. With i_everySecond, each line comes
  // a second after the one before, from 09:00:00. Otherwise all have one time.
  explicit Log(const std::string& i_more = {}, const bool i_everySecond = false)
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-ui-{}.log", std::random_device{}())) {
    std::ofstream out(m_path, std::ios::binary);
    for (uint32_t line = 0U; line < LINES; ++line) {
      const std::string clock =
          i_everySecond
              ? std::format("09:{:02}:{:02}.000", line / 60U, line % 60U)
              : std::string("09:21:04.103");
      out << std::format("11-29 {}  1  2 {} {}: line {}{}\n", clock,
                         line % 3U == 0U ? "W" : "I",
                         line % 2U == 0U ? "Even" : "Odd", line, i_more);
    }
  }
  Log(const Log&) = delete;
  Log& operator=(const Log&) = delete;
  ~Log() {
    std::error_code ignored;
    std::filesystem::remove(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

class Desk final : public Host, public FileDialogs {
 public:
  void chooseFiles(FilesDone i_done) override {
    i_done(ports::FileRefs::of(ports::VOLUME_ID_FILES, m_files));
  }
  void setClipboard(const std::string& i_text) override {
    m_clipboard = i_text;
  }

  bool openWindow(const std::string& i_ticket) override {
    tickets.push_back(i_ticket);
    return true;
  }

  void willChoose(std::vector<std::filesystem::path> i_files) {
    m_files = std::move(i_files);
  }
  const std::string& clipboard() const { return m_clipboard; }
  // The windows asked for, by their fork tickets.
  std::vector<std::string> tickets;
  void clearClipboard() { m_clipboard.clear(); }

  // Saving: the user names this file, and what was asked is kept.
  void chooseFolder(FolderDone i_done) override { i_done(std::nullopt); }
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override {
    m_suggested = i_suggestedName;
    i_done(m_saveTo);
  }
  // The captures, whose save writes nothing.
  VolumeOps captures() {
    VolumeOps ops;
    ops.list = [](const std::filesystem::path&,
                  const VolumeOps::ListDone& i_done) {
      i_done(FolderListing{});
    };
    ops.save = [this](const std::vector<std::filesystem::path>& i_sources,
                      const std::filesystem::path& i_destination,
                      const VolumeOps::Saved& i_done) {
      m_saved = i_sources;
      m_savedTo = i_destination;
      i_done(uint64_t{4321U});
    };
    return ops;
  }
  void willSaveTo(std::optional<std::filesystem::path> i_file) {
    m_saveTo = std::move(i_file);
  }
  const std::string& suggested() const { return m_suggested; }
  const std::vector<std::filesystem::path>& saved() const { return m_saved; }
  const std::filesystem::path& savedTo() const { return m_savedTo; }

 private:
  std::vector<std::filesystem::path> m_files;
  std::string m_clipboard;
  std::optional<std::filesystem::path> m_saveTo;
  std::string m_suggested;
  std::vector<std::filesystem::path> m_saved;
  std::filesystem::path m_savedTo;
};

class Fonts {
 public:
  Fonts() {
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

// Which view the test draws.
enum Shown : uint8_t {
  SHOWN_WINDOW = 0,  // AppView
  SHOWN_WIDGET,      // LogcatWidgetView, as the integrated view has it
  // As a logcat app has its Logcat page: the menu bar above AppView, with the
  // hand-over from the bar to the log.
  SHOWN_STANDALONE,
  SHOWN_MAX,
};

// Whether an app under test offers devices, with New window, as both apps do.
// Its menu bar, which is not drawn here, chooses the device.
enum Devices : uint8_t {
  DEVICES_NONE = 0,
  DEVICES_OFFERED,
  DEVICES_MAX,
};

class Viewer {
 public:
  explicit Viewer(const Devices i_devices = DEVICES_NONE,
                  const Shown i_shown = SHOWN_WINDOW)
      : m_shown(i_shown) {
    if (i_devices == DEVICES_OFFERED) {
      m_memory.offers = {.devices = true, .newWindow = true};
    }
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(1440.0F, 900.0F);
    // So that Ctrl is the command key on every system the tests run on.
    io.ConfigMacOSXBehaviors = false;
    const auto fonts = ui::Fonts::load(m_fontFiles.data());
    REQUIRE(fonts.has_value());
    m_look.fonts = *fonts;
    // What Dear ImGui copies itself, as its text fields do, is kept here, and
    // not put on the clipboard of the system the tests run on.
    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    platform.Platform_ClipboardUserData = this;
    platform.Platform_SetClipboardTextFn = [](ImGuiContext* const i_context,
                                              const char* const i_text) {
      static_cast<Viewer*>(i_context->PlatformIO.Platform_ClipboardUserData)
          ->m_textCopied = i_text;
    };
    platform.Platform_GetClipboardTextFn = [](ImGuiContext* const i_context) {
      return static_cast<Viewer*>(
                 i_context->PlatformIO.Platform_ClipboardUserData)
          ->m_textCopied.c_str();
    };
    m_loop.start();
    frames(3U);
  }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() {
    m_engine.reset();
    m_loop.shutdown();
    m_pool.shutdown();
    ImGui::DestroyContext();
  }

  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      m_runtime.step();
      ui::Theme::apply(m_look.theme);
      if (m_shown == SHOWN_WIDGET) {
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport.WorkPos);
        ImGui::SetNextWindowSize(viewport.WorkSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
        ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration);
        ImGui::PopStyleVar();
        m_after = LogcatWidgetView::draw(
            m_runtime.state(), m_look, m_widgetMemory, m_runtime.dispatcher());
        m_fullViews += m_after.fullViewPressed ? 1U : 0U;
        m_filterViews += m_after.filtersPressed ? 1U : 0U;
        ImGui::End();
      } else if (m_shown == SHOWN_STANDALONE) {
        m_bar.step();
        apps::HandOver::run(m_bar.state(), m_links, m_bar.dispatcher());
        ui::FullWindow::begin("viewer");
        menubar::MenuBarView::draw({.state = m_bar.state(), .devices = true},
                                   m_look, m_bar.dispatcher());
        AppView::fill(m_runtime.state(), m_look, m_memory,
                      m_runtime.dispatcher());
        ui::FullWindow::end();
        menubar::ChangeDeviceDialog::draw(m_bar.state(), "Change device?",
                                          m_look, m_bar.dispatcher());
      } else {
        ui::FullWindow::begin("viewer");
        m_dropZone = AppView::fill(m_runtime.state(), m_look, m_memory,
                                   m_runtime.dispatcher())
                         .dropZone;
        ui::FullWindow::end();
      }
      ImGui::EndFrame();
    }
  }

  // Draws until i_done accepts the state. False after 10 seconds.
  template <class Predicate>
  bool until(const Predicate& i_done) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
      frames(2U);
      if (i_done(state())) {
        frames(5U);  // let the views catch up
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
  }

  void click(const Point& i_at) {
    // Long enough since the last click that this is not its second.
    frames(30U);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_at.x, i_at.y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(3U);
  }

  // Presses at i_from, moves to i_to on the way, and lets go there.
  void drag(const Point& i_from, const Point& i_to) {
    constexpr uint32_t STEPS = 4U;
    frames(30U);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_from.x, i_from.y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frames(2U);
    for (uint32_t step = 1U; step <= STEPS; ++step) {
      const float part = static_cast<float>(step) / static_cast<float>(STEPS);
      io.AddMousePosEvent(i_from.x + ((i_to.x - i_from.x) * part),
                          i_from.y + ((i_to.y - i_from.y) * part));
      frames(1U);
    }
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frames(3U);
  }
  void rightClick(const Point& i_at) {
    frames(30U);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_at.x, i_at.y);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    frames(2U);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    frames(5U);
  }

  // Right-clicks at i_at, and clicks the item that is i_item from the top left
  // of the menu. The menu comes up there, or higher up if it would not fit.
  void menu(const Point& i_at, const Point& i_item) {
    rightClick(i_at);
    const ImVec2 corner = menuCorner();
    click({corner.x + i_item.x, corner.y + i_item.y});
  }

  // As menu, after the mouse rests on i_parent to open its sub-menu.
  void subMenu(const Point& i_at, const Point& i_parent, const Point& i_item) {
    rightClick(i_at);
    const ImVec2 corner = menuCorner();
    ImGui::GetIO().AddMousePosEvent(corner.x + i_parent.x,
                                    corner.y + i_parent.y);
    frames(3U);
    click({corner.x + i_item.x, corner.y + i_item.y});
  }

  static ImVec2 menuCorner() {
    const ImGuiContext& context = *ImGui::GetCurrentContext();
    REQUIRE(!context.OpenPopupStack.empty());
    return context.OpenPopupStack.back().Window->Pos;
  }

  void type(const char* const i_text) {
    ImGui::GetIO().AddInputCharactersUTF8(i_text);
    frames(3U);
  }

  void press(const ImGuiKey i_key) {
    ImGui::GetIO().AddKeyEvent(i_key, true);
    frames(2U);
    ImGui::GetIO().AddKeyEvent(i_key, false);
    frames(3U);
  }

  // Ctrl+F, which Dear ImGui reports for ⌘F on macOS.
  void find() {
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    frames(2U);
    press(ImGuiKey_F);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    frames(2U);
  }

  // Turns the wheel at i_at, by i_notches, a negative number being down.
  void wheel(const Point& i_at, const float i_notches) {
    frames(30U);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(i_at.x, i_at.y);
    frames(3U);
    io.AddMouseWheelEvent(0.0F, i_notches);
    frames(5U);
  }

  void copy() {
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    frames(2U);
    press(ImGuiKey_C);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    frames(2U);
  }

  // Opens the log with the button, and Enter in the dialog that follows.
  bool open(const Log& i_log) {
    m_desk.willChoose({i_log.path()});
    click(OPEN_FILES);
    if (!state().files.ordering) {
      return false;
    }
    press(ImGuiKey_Enter);
    return until([](const AppState& i_state) {
      return std::holds_alternative<FilesLoaded>(i_state.files.phase) &&
             !i_state.log.rows.held.empty();
    });
  }

  // Waits for the log to show this many rows, loaded and drawn.
  bool shows(const uint64_t i_rows) {
    return until([i_rows](const AppState& i_state) {
      return std::holds_alternative<FilesLoaded>(i_state.files.phase) &&
             std::holds_alternative<RowsShowing>(i_state.log.rows.phase) &&
             i_state.log.rows.rowCount == i_rows && !i_state.log.rows.pending;
    });
  }

  // How often the app has asked to be drawn again. An idle window that keeps
  // asking would use the processor without end.
  uint32_t wakesWhileIdle() {
    frames(30U);
    const uint32_t before = m_wakes;
    frames(60U);
    return m_wakes - before;
  }

  FakeDeviceService& devices() { return m_devices; }
  MemoryTempFileStore& captures() { return m_captures; }
  const AppState& state() const { return m_runtime.state(); }
  const AppViewMemory& memory() const { return m_memory; }
  // Of the last frame.
  const std::optional<DropZone>& dropZone() const { return m_dropZone; }
  // For the full view and for the widget. Null takes it away.
  void suggestFrom(FieldSuggester* const i_suggester) {
    m_memory.suggester = i_suggester;
    m_widgetMemory.suggester = i_suggester;
  }
  // One more tab in the side panel. Null takes it away.
  void addTab(SideTabExtra* const i_tab) { m_memory.sideTabExtra = i_tab; }
  const std::string& clipboard() const { return m_desk.clipboard(); }
  // What Dear ImGui copied, as a text field does with Ctrl+C.
  const std::string& textCopied() const { return m_textCopied; }
  // The width of i_text in the log's font.
  float logWidth(const std::string_view i_text) const {
    const ui::FontRef& font = m_look.fonts.log;
    return font.font
        ->CalcTextSizeA(font.size, FLT_MAX, 0.0F, i_text.data(),
                        i_text.data() + i_text.size())
        .x;
  }
  Desk& desk() { return m_desk; }
  // How often the widget asked for the full view, and for its filter list.
  uint32_t fullViews() const { return m_fullViews; }
  uint32_t filterViews() const { return m_filterViews; }

  // The captures, saved to a file the user names.
  void startVolumes() {
    VolumeSpec spec;
    spec.id = ports::VOLUME_ID_CAPTURES;
    spec.save = SAVE_KIND_FILE;
    m_volumes.add(spec, m_desk.captures());
    send(AppStarted{m_volumes.specs()});
  }

  void send(const AppMsg& i_msg) {
    m_runtime.dispatch(i_msg);
    frames(2U);
  }

  // To the menu bar of SHOWN_STANDALONE, which has no source of its own:
  // the devices go to it as they go to the log.
  void toBar(const menubar::MenuBarMsg& i_msg) {
    m_bar.dispatch(i_msg);
    frames(2U);
  }
  const menubar::MenuBarState& bar() const { return m_bar.state(); }

  // The window of the dialog of a change of device, once it is open.
  static const ImGuiWindow* dialog() {
    for (const ImGuiWindow* const window :
         ImGui::GetCurrentContext()->Windows) {
      if (std::string(window->Name) == "change-device" && window->WasActive) {
        return window;
      }
    }
    return nullptr;
  }

 private:
  Fonts m_fontFiles;
  ui::Look m_look;
  std::string m_textCopied;
  platform::StdFileSystem m_files;
  platform::ThreadPool m_pool{4U};
  FakeDeviceService m_devices;
  MemoryTempFileStore m_captures;
  StreamingFiles m_routed{m_files, m_captures};
  TestDeviceLoop m_loop{m_devices};
  CaptureService m_streamer{m_loop.router(), m_devices, m_captures, [] {}};
  std::unique_ptr<Engine> m_engine = bridge::LocalBridge::connect(
      Ports{m_routed, m_pool, &m_streamer}, EngineSettings{}, [] {});
  Desk m_desk;
  Volumes m_volumes;  // given what the desk saves with, when a test starts it
  LogcatEffects m_effects{*m_engine, m_desk, m_volumes, &m_desk, &m_streamer};
  EngineSource m_source{*m_engine};
  StreamSource m_streamSource{m_streamer};
  uint32_t m_wakes = 0U;
  mvu::Runtime<AppUpdate> m_runtime{
      {}, m_effects, {m_source, m_streamSource}, [this] { ++m_wakes; }};
  // The menu bar of SHOWN_STANDALONE, and its link to the log.
  apps::LogcatLink m_logcatLink{m_runtime};
  std::array<apps::FeatureLink*, 1U> m_links{&m_logcatLink};
  apps::MenuBarEffects m_barEffects{m_links, &m_devices, nullptr};
  mvu::Runtime<menubar::MenuBarUpdate> m_bar{
      {}, m_barEffects, {}, [this] { ++m_wakes; }};
  AppViewMemory m_memory;
  Shown m_shown;
  LogcatWidgetMemory m_widgetMemory;
  std::optional<DropZone> m_dropZone;
  LogcatWidgetResult m_after;
  uint32_t m_fullViews = 0U;
  uint32_t m_filterViews = 0U;
};

std::string written(const uint32_t i_line) {
  return std::format("11-29 09:21:04.103     1     2 {} {:<8}: line {}",
                     i_line % 3U == 0U ? "W" : "I",
                     i_line % 2U == 0U ? "Even" : "Odd", i_line);
}

// The message of the line in the detail panel.
std::string detail(const AppState& i_state) {
  if (!i_state.log.detail) {
    return {};
  }
  const Row& row = i_state.log.detail->line;
  return std::string(RowText::of(row, row.message));
}

TEST_CASE("UI: files are opened, a line clicked, and lines copied") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));

  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  REQUIRE(detail(viewer.state()) == "line 2");
  // Shift and the arrows extend the selection, and ⌘C copies it.
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.press(ImGuiKey_DownArrow);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
  viewer.copy();
  REQUIRE(viewer.clipboard() == written(2U) + "\n" + written(3U));
}

// The top left of the fields of the selected line, inside the padding of the
// panel. The panel's child is named "line".
Point detailCorner() {
  for (const ImGuiWindow* const window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && std::string_view(window->Name).find("/line_") !=
                              std::string_view::npos) {
      return {window->Pos.x + 8.0F, window->Pos.y + 4.0F};
    }
  }
  FAIL("the selected line is not shown");
  return {};
}

// The time of the selected line, which is the first field in one column or in
// two: where its value starts, half way down its line. The labels are 48 wide.
Point timeValue() {
  const Point corner = detailCorner();
  return {corner.x + 48.0F + 1.0F, corner.y + 12.0F};
}

TEST_CASE("UI: a part of a field of the selected line is copied") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  REQUIRE(detail(viewer.state()) == "line 2");

  // The date, of the time "11-29 09:21:04.103".
  const Point start = timeValue();
  viewer.drag(start, {start.x + viewer.logWidth("11-29"), start.y});
  viewer.copy();
  REQUIRE(viewer.textCopied() == "11-29");
  // The field has the keyboard, so the selected log lines are not copied.
  REQUIRE(viewer.clipboard().empty());

  // While the menu is open, the field still shows what is selected, and the
  // menu copies it.
  viewer.rightClick(start);
  const ImGuiContext& context = *ImGui::GetCurrentContext();
  REQUIRE(context.ActiveId != 0U);
  REQUIRE(context.InputTextState.ID == context.ActiveId);
  REQUIRE(context.InputTextState.HasSelection());
  const ImVec2 corner = Viewer::menuCorner();
  viewer.click({corner.x + MENU_COPY.x, corner.y + MENU_COPY.y});
  REQUIRE(viewer.textCopied() == "11-29");
}

TEST_CASE(
    "UI: the menu of a field copies all of it, when nothing is selected") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  REQUIRE(detail(viewer.state()) == "line 2");

  viewer.menu(timeValue(), MENU_COPY);
  REQUIRE(viewer.textCopied() == "11-29 09:21:04.103");
  REQUIRE(viewer.clipboard().empty());
}

TEST_CASE("UI: a level button applies at once, and again lets go") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.click(LEVEL_W);
  REQUIRE(viewer.shows(LINES / 3U));
  viewer.click(LEVEL_W);
  REQUIRE(viewer.shows(LINES));
}

TEST_CASE("UI: the quick filter applies on Enter, or once typing pauses") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(TAG_FIELD);
  viewer.type("even");
  // Not at once: typing may go on.
  REQUIRE(viewer.state().filters.applied.quick.tag == std::nullopt);
  viewer.frames(40U);  // two thirds of a second
  REQUIRE(viewer.shows(LINES / 2U));

  // The tag field is wide now, so the message starts further to the right.
  viewer.click({MESSAGE_FIELD.x + 250.0F, MESSAGE_FIELD.y});
  viewer.type("line 1");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.state().filters.applied.quick.message.has_value());
  // Even tags, and a message holding "line 1": 10, 12, ... and 100 to 198.
  REQUIRE(viewer.shows(55U));

  // The quick filter's row in the panel drops it.
  viewer.click(QUICK_ROW_REMOVE);
  REQUIRE(viewer.shows(LINES));
}

// Types a value in the tag field, keeps it with Enter, and waits until the
// recent list has it on top.
void keepTag(Viewer& i_viewer, const std::string& i_value) {
  i_viewer.click(TAG_FIELD);
  i_viewer.type(i_value.c_str());
  i_viewer.press(ImGuiKey_Enter);
  REQUIRE(i_viewer.until([&i_value](const AppState& i_state) {
    return !i_state.filters.recent[QUICK_FIELD_TAG].empty() &&
           i_state.filters.recent[QUICK_FIELD_TAG].front() == i_value;
  }));
  i_viewer.send(ToFilters{QuickCleared{}});
  i_viewer.frames(5U);
}

TEST_CASE("UI: a quick field opens its drop-down, and Enter keeps the value") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(TAG_FIELD);
  REQUIRE(viewer.memory().top.suggest.open == SUGGEST_FIELD_TAG);
  REQUIRE(!viewer.memory().top.suggest.selected.has_value());
  // Nothing was recent, and the first value comes only with Enter.
  viewer.type("even");
  REQUIRE(viewer.memory().top.suggest.open == SUGGEST_FIELD_TAG);
  REQUIRE(viewer.state().filters.recent[QUICK_FIELD_TAG].empty());
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG] == RecentValues{"even"};
  }));
  REQUIRE(!viewer.memory().top.suggest.open.has_value());
}

TEST_CASE("UI: the quick field that the user is in is wider") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  const auto wide = [&viewer] { return viewer.memory().top.quick.wide; };
  const auto place = [&viewer] {
    return viewer.memory().top.suggest.place.transform(
        [](const SuggestPlace& i_place) { return i_place.field; });
  };
  // It takes 360 from the message, and the fields at its right move by that.
  constexpr float EXTRA = 360.0F;
  constexpr Point PID_FIELD{240.0F, 20.0F};
  constexpr Point TID_FIELD{350.0F, 20.0F};
  constexpr Point TAG_CASE{603.0F, 20.0F};
  CHECK_FALSE(wide().has_value());

  viewer.click(PID_FIELD);
  viewer.frames(2U);
  CHECK(wide() == SUGGEST_FIELD_PID);
  // Its new part is the field too.
  viewer.click({TID_FIELD.x, TID_FIELD.y});
  viewer.frames(2U);
  CHECK(place() == SUGGEST_FIELD_PID);

  // The next field, where it is now. It is still under the mouse after that.
  for (uint32_t click = 0U; click < 2U; ++click) {
    viewer.click({TID_FIELD.x + EXTRA, TID_FIELD.y});
    viewer.frames(2U);
    CHECK(place() == SUGGEST_FIELD_TID);
    CHECK(wide() == SUGGEST_FIELD_TID);
  }

  // A button that moves back after the click gets the click.
  viewer.click({TAG_FIELD.x + EXTRA, TAG_FIELD.y});
  viewer.frames(2U);
  CHECK(wide() == SUGGEST_FIELD_TAG);
  viewer.click({TAG_CASE.x + EXTRA, TAG_CASE.y});
  viewer.frames(5U);
  CHECK(viewer.state().filters.quickMatchCase.at(QUICK_FIELD_TAG));
  CHECK_FALSE(wide().has_value());

  // The level buttons do not move.
  viewer.click(TAG_FIELD);
  viewer.click(LEVEL_W);
  REQUIRE(viewer.shows(LINES / 3U));
  viewer.click(MESSAGE_FIELD);
  viewer.frames(2U);
  CHECK(place() == SUGGEST_FIELD_MESSAGE);
  CHECK_FALSE(wide().has_value());
}

TEST_CASE("UI: a click outside keeps the value one time") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(TAG_FIELD);
  viewer.type("odd");
  // Before the pause of typing is over.
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG] == RecentValues{"odd"};
  }));
  REQUIRE(viewer.state().filters.applied.quick.tag.has_value());
  REQUIRE(!viewer.memory().top.suggest.open.has_value());
  viewer.frames(60U);
  REQUIRE(viewer.state().filters.recent[QUICK_FIELD_TAG].size() == 1U);
}

TEST_CASE("UI: a click on a recent value picks it, and only it is kept") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  keepTag(viewer, "even");
  keepTag(viewer, "odd");
  REQUIRE(viewer.state().filters.recent[QUICK_FIELD_TAG] ==
          RecentValues{"odd", "even"});

  viewer.click(TAG_FIELD);
  REQUIRE(viewer.memory().top.suggest.open == SUGGEST_FIELD_TAG);
  viewer.click(TAG_SECOND_ROW);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG] ==
           RecentValues{"even", "odd"};
  }));
  REQUIRE(viewer.state().filters.quick.tag.transform(
              [](const TextMatch& i_match) { return i_match.pattern; }) ==
          "even");
  REQUIRE(!viewer.memory().top.suggest.open.has_value());
  REQUIRE(viewer.shows(LINES / 2U));
}

TEST_CASE("UI: a pick does not keep the half-typed text before it") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  keepTag(viewer, "even");
  keepTag(viewer, "odd");

  viewer.click(TAG_FIELD);
  viewer.type("ev");
  viewer.click({TAG_LEFT + 40.0F, 47.0F});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG] ==
           RecentValues{"even", "odd"};
  }));
  viewer.frames(60U);
  REQUIRE(viewer.state().filters.recent[QUICK_FIELD_TAG] ==
          RecentValues{"even", "odd"});
}

TEST_CASE(
    "UI: Down and Enter pick a value, and Enter with none keeps the text") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  keepTag(viewer, "even");
  keepTag(viewer, "odd");

  viewer.click(TAG_FIELD);
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_DownArrow);
  REQUIRE(viewer.memory().top.suggest.selected == std::optional<size_t>{1U});
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG] ==
           RecentValues{"even", "odd"};
  }));
  REQUIRE(viewer.state().filters.quick.tag.transform(
              [](const TextMatch& i_match) { return i_match.pattern; }) ==
          "even");

  // No row chosen: the text stays.
  viewer.send(ToFilters{QuickCleared{}});
  viewer.click(TAG_FIELD);
  viewer.type("odd");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.recent[QUICK_FIELD_TAG].front() == "odd";
  }));
  REQUIRE(viewer.state().filters.quick.tag.transform(
              [](const TextMatch& i_match) { return i_match.pattern; }) ==
          "odd");
}

TEST_CASE("UI: the search keeps a pattern on Enter, and picks it again") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(SEARCH_FIELD);
  REQUIRE(viewer.memory().top.suggest.open == SUGGEST_FIELD_SEARCH);
  viewer.type("line 4");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.search.recent == RecentValues{"line 4"} &&
           std::holds_alternative<SearchDone>(i_state.search.phase);
  }));
  viewer.send(ToSearch{SearchEdited{{"", true}}});
  viewer.click(SEARCH_FIELD);
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.state().search.entered.pattern == "line 4");
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.search.sentText == std::nullopt &&
           std::holds_alternative<SearchDone>(i_state.search.phase);
  }));
}

// Suggests two rows for a text with a letter, and holds it. A pick replaces the
// whole text by the text of the row and "!".
class Names final : public FieldSuggester {
 public:
  void see(const std::optional<FieldText>& i_field) override {
    seen = i_field.transform(
        [](const FieldText& i_text) { return std::string(i_text.text); });
    const bool named =
        seen &&
        seen->find_first_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos;
    m_rows.groups.clear();
    if (named) {
      m_rows.groups.push_back({"Tags", {row("Even"), row("Odd")}});
    }
    m_rows.note = note;
    m_held = named && holds;
  }
  const FieldRows& rows() override { return m_rows; }
  bool isHeld() const override { return m_held; }
  void pick(const size_t i_row, const FieldText& i_now) override {
    picked = i_row;
    before = std::string(i_now.text);
    if (edits) {
      const std::string text = m_rows.groups.front().rows.at(i_row).text;
      m_edit = FieldEdit{"^" + text + "$", text.size() + 2U};
    }
  }
  std::optional<FieldEdit> takeEdit(const FieldText&) override {
    return std::exchange(m_edit, std::nullopt);
  }

  bool holds = true;
  bool edits = true;
  std::string note;
  std::optional<std::string> seen;
  std::optional<size_t> picked;
  std::string before;

 private:
  static FieldRow row(const std::string& i_text) {
    FieldRow made;
    made.text = i_text;
    return made;
  }
  FieldRows m_rows;
  std::optional<FieldEdit> m_edit;
  bool m_held = false;
};

std::string quickTag(const Viewer& i_viewer) {
  const std::optional<TextMatch>& tag = i_viewer.state().filters.quick.tag;
  return tag ? tag->pattern : std::string();
}

// The middle of a line of the drop-down under the tag field.
Point tagLine(const float i_line) {
  return {TAG_LEFT + 40.0F, 47.0F + 22.0F * i_line};
}

TEST_CASE("UI: a click on a suggestion replaces the text, and applies it") {
  const Log log;
  Names names;
  Viewer viewer;
  viewer.suggestFrom(&names);
  REQUIRE(viewer.open(log));

  viewer.click(TAG_FIELD);
  viewer.type("ev");
  CHECK(names.seen == "ev");
  // Held: a pause does not apply it.
  viewer.frames(60U);
  CHECK_FALSE(viewer.state().filters.applied.quick.tag.has_value());
  // Under the heading.
  viewer.click(tagLine(1.0F));
  CHECK(names.picked == std::optional<size_t>{0U});
  CHECK(names.before == "ev");
  CHECK(quickTag(viewer) == "^Even$");
  REQUIRE(viewer.shows(LINES / 2U));
  CHECK_FALSE(viewer.memory().top.suggest.open.has_value());
  CHECK(viewer.state().filters.recent[QUICK_FIELD_TAG] ==
        RecentValues{"^Even$"});
  // The field has the keyboard, with the cursor at the end.
  viewer.type("|^Odd$");
  CHECK(quickTag(viewer) == "^Even$|^Odd$");
  CHECK(viewer.memory().top.suggest.open == SUGGEST_FIELD_TAG);
  // Leaving the field applies it, held or not.
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 4.0F * ROW});
  REQUIRE(viewer.shows(LINES));
  CHECK_FALSE(names.seen.has_value());
}

TEST_CASE("UI: the keys go through the recent values, then the suggestions") {
  const Log log;
  Names names;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  keepTag(viewer, "even");
  viewer.suggestFrom(&names);

  viewer.click(TAG_FIELD);
  viewer.type("e");
  viewer.press(ImGuiKey_DownArrow);  // "even"
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_DownArrow);  // "Odd"
  viewer.press(ImGuiKey_DownArrow);  // no more
  CHECK(viewer.memory().top.suggest.selected == std::optional<size_t>{2U});
  viewer.press(ImGuiKey_Enter);
  CHECK(names.picked == std::optional<size_t>{1U});
  CHECK(quickTag(viewer) == "^Odd$");
  REQUIRE(viewer.shows(LINES / 2U));
  // Enter on the row did not keep the half-typed text.
  CHECK(viewer.state().filters.recent[QUICK_FIELD_TAG] ==
        RecentValues{"^Odd$", "even"});
  viewer.type("|x");
  CHECK(quickTag(viewer) == "^Odd$|x");

  // A recent value replaces the whole text, and the suggester hears nothing.
  names.picked.reset();
  viewer.press(ImGuiKey_Escape);
  viewer.send(ToFilters{QuickCleared{}});
  viewer.click(TAG_FIELD);
  viewer.type("eve");
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_Enter);
  CHECK(quickTag(viewer) == "even");
  CHECK_FALSE(names.picked.has_value());
}

TEST_CASE("UI: a held text applies with Enter, and one not held by itself") {
  const Log log;
  Names names;
  Viewer viewer;
  viewer.suggestFrom(&names);
  REQUIRE(viewer.open(log));
  viewer.click(TAG_FIELD);
  viewer.type("Even");
  viewer.frames(60U);
  CHECK_FALSE(viewer.state().filters.applied.quick.tag.has_value());
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.shows(LINES / 2U));
  viewer.send(ToFilters{QuickCleared{}});
  REQUIRE(viewer.shows(LINES));

  names.holds = false;
  viewer.click(TAG_FIELD);
  viewer.type("Even");
  viewer.frames(40U);
  REQUIRE(viewer.shows(LINES / 2U));
}

TEST_CASE("UI: a pick that changes nothing gives the keyboard back") {
  const Log log;
  Names names;
  names.edits = false;
  Viewer viewer;
  viewer.suggestFrom(&names);
  REQUIRE(viewer.open(log));
  viewer.click(TAG_FIELD);
  viewer.type("ev");
  viewer.click(tagLine(1.0F));
  REQUIRE(names.picked.has_value());
  CHECK(quickTag(viewer) == "ev");
  viewer.type("en");
  CHECK(quickTag(viewer) == "even");

  // So does a click on the heading, and the drop-down stays.
  names.picked.reset();
  viewer.click(tagLine(0.0F));
  CHECK_FALSE(names.picked.has_value());
  CHECK(viewer.memory().top.suggest.open == SUGGEST_FIELD_TAG);
  viewer.type("x");
  CHECK(quickTag(viewer) == "evenx");
  CHECK(viewer.wakesWhileIdle() < 60U);
}

TEST_CASE("UI: with the recent values off, only suggestions show") {
  const Log log;
  Names names;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  keepTag(viewer, "even");
  viewer.send(RecentShownSet{false});
  viewer.suggestFrom(&names);

  viewer.click(TAG_FIELD);
  viewer.type("e");
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_Enter);
  CHECK(names.picked == std::optional<size_t>{0U});
  REQUIRE(viewer.shows(LINES / 2U));
  // Nothing is kept, and nothing is lost.
  CHECK(viewer.state().filters.recent[QUICK_FIELD_TAG] == RecentValues{"even"});

  // No suggester and no recent values: Down has nothing to choose.
  viewer.press(ImGuiKey_Escape);
  viewer.suggestFrom(nullptr);
  viewer.click(TAG_FIELD);
  viewer.press(ImGuiKey_DownArrow);
  CHECK_FALSE(viewer.memory().top.suggest.selected.has_value());
}

TEST_CASE("UI: a suggestion in the filter dialog only changes the text") {
  const Log log;
  Names names;
  Viewer viewer;
  viewer.suggestFrom(&names);
  REQUIRE(viewer.open(log));
  viewer.click(ADD_FILTER);
  viewer.click(DIALOG_TAG);
  viewer.type("od");
  CHECK(names.seen == "od");
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_DownArrow);
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.memory().filterDialog.open);
  CHECK(viewer.memory().filterDialog.patterns.at(QUICK_FIELD_TAG) == "^Odd$");
  viewer.type("|ev");
  CHECK(viewer.memory().filterDialog.patterns.at(QUICK_FIELD_TAG) ==
        "^Odd$|ev");
  // A click on the first row, under the heading, in front of the dialog.
  viewer.click({DIALOG_TAG.x, DIALOG_TAG.y + 12.0F + 4.0F + 33.0F});
  REQUIRE(viewer.memory().filterDialog.open);
  CHECK(viewer.memory().filterDialog.patterns.at(QUICK_FIELD_TAG) == "^Even$");
  viewer.type("|x");
  // Enter with no row chosen applies the dialog.
  viewer.press(ImGuiKey_Enter);
  CHECK_FALSE(viewer.memory().filterDialog.open);
  REQUIRE(viewer.state().filters.active.size() == 1U);
  CHECK(viewer.state().filters.active.front().filter.when.tag.transform(
            [](const TextMatch& i_match) { return i_match.pattern; }) ==
        "^Even$|x");
  CHECK_FALSE(names.seen.has_value());
}

TEST_CASE("UI: a filter is added in the dialog, unticked and applied") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(ADD_FILTER);
  viewer.click(DIALOG_NEGATIVE);
  viewer.click(DIALOG_TAG);
  viewer.type("Odd");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.state().filters.active.size() == 1U);
  REQUIRE(viewer.state().filters.active[0].filter.kind == FILTER_KIND_NEGATIVE);
  REQUIRE(viewer.shows(LINES / 2U));

  // Unticking waits for Apply.
  viewer.click(FIRST_CHECKBOX);
  REQUIRE(!viewer.state().filters.active[0].filter.enabled);
  REQUIRE(viewer.state().log.rows.rowCount == LINES / 2U);
  viewer.click(APPLY_LIST);
  REQUIRE(viewer.shows(LINES));
}

TEST_CASE("UI: the dialog sets a filter's color and style") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(ADD_FILTER);
  viewer.click(DIALOG_COLOR_KIND);
  viewer.click(DIALOG_RED);
  viewer.click(DIALOG_HIGHLIGHT);
  viewer.click(DIALOG_TAG);
  viewer.type("Odd");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.state().filters.active.size() == 1U);
  const FilterItem& first = viewer.state().filters.active[0];
  REQUIRE(first.color == ui::UserColor{ui::USER_HUE_RED, ui::USER_SHADE_TRUE});
  REQUIRE(first.style == ui::USER_COLOR_STYLE_HIGHLIGHT);

  // More colors opens all 40.
  viewer.click(ADD_FILTER);
  viewer.click(DIALOG_COLOR_KIND);
  viewer.click(DIALOG_MORE_COLORS);
  viewer.click(MENU_RED_LIGHTEST);
  viewer.click(DIALOG_TAG);
  viewer.type("Even");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.state().filters.active.size() == 2U);
  const FilterItem& second = viewer.state().filters.active[1];
  REQUIRE(second.color ==
          ui::UserColor{ui::USER_HUE_RED, ui::USER_SHADE_LIGHTEST});
  REQUIRE(second.style == ui::USER_COLOR_STYLE_TEXT);
}

// The window drawn in the last frame whose name has i_part, such as "/search_"
// for the child area "search". Null if none was drawn.
const ImGuiWindow* shownWindow(const std::string_view i_part) {
  for (const ImGuiWindow* const window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active &&
        std::string_view(window->Name).find(i_part) != std::string_view::npos) {
      return window;
    }
  }
  return nullptr;
}

// The bottom of the log, which is the top of the status line when nothing is
// under the log.
float logBottom() {
  const ImGuiWindow* const log = shownWindow("/log_");
  REQUIRE(log != nullptr);
  return log->Pos.y + log->Size.y;
}

// Far more than 10 lines of the message column.
std::string longEnd() {
  std::string text;
  for (uint32_t word = 0U; word < 500U; ++word) {
    text += " word";
  }
  return text;
}

TEST_CASE("UI: the page's lines are for the log and the search results") {
  const Log log(longEnd());
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click(SEARCH_FIELD);
  viewer.type("line");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           i_state.search.results.rowCount == LINES;
  }));
  viewer.frames(5U);
  const uint64_t inLog = viewer.state().log.rows.visible.count;
  const uint64_t inResults = viewer.state().search.results.visible.count;

  // The widget's number changes nothing here.
  viewer.send(MaxLinesSet{LOG_VIEW_KIND_WIDGET, 10U});
  viewer.frames(5U);
  CHECK(viewer.state().log.rows.visible.count == inLog);

  viewer.send(MaxLinesSet{LOG_VIEW_KIND_PAGE, 10U});
  // A row is 8.2 times as tall, once the engine sent it.
  CHECK(viewer.until([&](const AppState& i_state) {
    return i_state.log.rows.visible.count <= inLog / 8U + 1U &&
           i_state.search.results.visible.count <= inResults / 8U + 1U;
  }));

  // The third line of the first row is where a third row was.
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  CHECK(testsupport::Required::of(viewer.state().log.rows.selection).cursor ==
        0U);
}

TEST_CASE("UI: a result is shown in a log whose rows are tall") {
  const Log log(longEnd());
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.send(MaxLinesSet{LOG_VIEW_KIND_PAGE, 10U});
  viewer.click(SEARCH_FIELD);
  viewer.type("line 400");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           !i_state.search.results.held.empty();
  }));
  viewer.click(FIRST_RESULT);
  REQUIRE(viewer.shows(LINES));
  viewer.frames(10U);
  const ui::RowRange& visible = viewer.state().log.rows.visible;
  CHECK(visible.first <= 400U);
  CHECK(visible.first + visible.count > 400U);
}

TEST_CASE("UI: the widget has its own number of lines") {
  const Log log(longEnd());
  Viewer viewer(DEVICES_NONE, SHOWN_WIDGET);
  viewer.send(ToFiles{FilesChosen{{{ports::VOLUME_ID_FILES, log.path()}}}});
  viewer.send(ToFiles{FilesOpenPressed{}});
  REQUIRE(viewer.shows(LINES));
  viewer.frames(5U);
  const uint64_t inWidget = viewer.state().log.rows.visible.count;

  // The page's number changes nothing here.
  viewer.send(MaxLinesSet{LOG_VIEW_KIND_PAGE, 10U});
  viewer.frames(5U);
  CHECK(viewer.state().log.rows.visible.count == inWidget);
  viewer.send(MaxLinesSet{LOG_VIEW_KIND_WIDGET, 10U});
  viewer.frames(5U);
  CHECK(viewer.state().log.rows.visible.count <= inWidget / 8U + 1U);
}

TEST_CASE("UI: the search results show only while there is a search") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  const float bottom = ImGui::GetIO().DisplaySize.y - ui::STATUS_BAR_HEIGHT;
  REQUIRE(shownWindow("/search_") == nullptr);
  REQUIRE(logBottom() == bottom);

  viewer.click(SEARCH_FIELD);
  viewer.type("line 4");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(shownWindow("/search_") != nullptr);
  REQUIRE(logBottom() < bottom);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase);
  }));

  // The x at the right end of the header of the search results.
  const ImGuiWindow* const results = shownWindow("/search_");
  REQUIRE(results != nullptr);
  viewer.click({results->Pos.x + results->Size.x - ui::SPACING_4 -
                    (ui::CONTROL_HEIGHT / 2.0F),
                results->Pos.y + ui::SPACING_4 + (ui::CONTROL_HEIGHT / 2.0F)});
  REQUIRE(std::holds_alternative<SearchIdle>(viewer.state().search.phase));
  viewer.frames(1U);
  REQUIRE(shownWindow("/search_") == nullptr);
  REQUIRE(logBottom() == bottom);
  // The text stays in the field, so Enter searches again.
  REQUIRE(viewer.state().search.entered.pattern == "line 4");
}

TEST_CASE("UI: a refused search shows the search results with the reason") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(REGEX_BUTTON);
  viewer.click(SEARCH_FIELD);
  viewer.type("(line");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.search.refusal.has_value();
  }));
  viewer.frames(1U);
  REQUIRE(shownWindow("/search_") != nullptr);

  // A change of the text forgets the refusal.
  viewer.click(SEARCH_FIELD);
  viewer.type(")");
  viewer.frames(1U);
  REQUIRE(!viewer.state().search.refusal.has_value());
  REQUIRE(shownWindow("/search_") == nullptr);
}

TEST_CASE("UI: the selected line is in the side panel, under both tabs") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  REQUIRE(detail(viewer.state()) == "line 2");
  const ImGuiWindow* const side = shownWindow("/side_");
  REQUIRE(side != nullptr);
  const ImGuiWindow* line = shownWindow("/line_");
  REQUIRE(line != nullptr);
  REQUIRE(std::string_view(line->Name).find("/side_") !=
          std::string_view::npos);

  // Files, the first tab.
  viewer.click({side->Pos.x + 40.0F, side->Pos.y + 14.0F});
  REQUIRE(viewer.memory().sideTab == SIDE_TAB_EXPLORER);
  line = shownWindow("/line_");
  REQUIRE(line != nullptr);
  REQUIRE(std::string_view(line->Name).find("/side_") !=
          std::string_view::npos);
  REQUIRE(detail(viewer.state()) == "line 2");
}

namespace {

class OneMoreTab final : public SideTabExtra {
 public:
  bool isOffered() const override { return offered; }
  std::string_view label() const override { return "Plugins"; }
  void draw(const ui::Look&) override {
    ++draws;
    size = ImGui::GetContentRegionAvail();
  }

  bool offered = true;
  uint32_t draws = 0U;
  ImVec2 size;
};

}  // namespace

TEST_CASE("UI: the window can add a tab to the side panel, and take it away") {
  const Log log;
  Viewer viewer;
  OneMoreTab tab;
  viewer.addTab(&tab);
  REQUIRE(viewer.open(log));
  const ImGuiWindow* const side = shownWindow("/side_");
  REQUIRE(side != nullptr);
  CHECK(tab.draws == 0U);  // another tab shows
  // Files, Filters and Plugins, from the left.
  viewer.click({side->Pos.x + 150.0F, side->Pos.y + 14.0F});
  viewer.frames(1U);
  REQUIRE(viewer.memory().sideTab == SIDE_TAB_EXTRA);
  CHECK(tab.draws > 0U);
  CHECK(tab.size.x > 200.0F);
  CHECK(tab.size.y > 100.0F);
  tab.offered = false;
  viewer.frames(1U);
  CHECK(viewer.memory().sideTab == SIDE_TAB_FILTERS);
}

TEST_CASE("UI: a search lists its lines, and a clicked one is shown") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  viewer.click(REGEX_BUTTON);  // the pattern is a regular expression
  viewer.click(SEARCH_FIELD);
  viewer.type("line 4[0-9][0-9]$");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           i_state.search.results.rowCount == 100U &&
           !i_state.search.results.held.empty() &&
           !i_state.search.results.pending;
  }));

  viewer.click({FIRST_RESULT.x, FIRST_RESULT.y + 3.0F * ROW});
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return detail(i_state) == "line 403"; }));
  // The log has brought it into view.
  const RowListState& rows = viewer.state().log.rows;
  REQUIRE(rows.visible.first <= 403U);
  REQUIRE(rows.visible.first + rows.visible.count > 403U);
  REQUIRE(!rows.jumpTo.has_value());
}

TEST_CASE("UI: Ctrl-click selects lines apart, which copy together") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));

  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW});
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 7.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 8.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW});  // takes it out
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.copy();
  REQUIRE(viewer.clipboard() ==
          written(2U) + "\n" + written(7U) + "\n" + written(8U));

  // The menu acts on all of them.
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 7.0F * ROW}, MENU_FILE_NAMES);
  const std::string file = log.path().filename().string();
  REQUIRE(viewer.clipboard() == std::format("{0}\n{0}\n{0}", file));
}

TEST_CASE("UI: Ctrl-click in the search results does not move the log") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.click(REGEX_BUTTON);  // the pattern is a regular expression
  viewer.click(SEARCH_FIELD);
  viewer.type("line 4[0-9][0-9]$");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           !i_state.search.results.held.empty() &&
           !i_state.search.results.pending;
  }));
  const uint64_t top = viewer.state().log.rows.scroll.position.row;
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
  viewer.click({FIRST_RESULT.x, FIRST_RESULT.y + 1.0F * ROW});
  viewer.click({FIRST_RESULT.x, FIRST_RESULT.y + 3.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
  viewer.frames(10U);
  REQUIRE(viewer.state().log.rows.scroll.position.row == top);
  const auto& selection = viewer.state().search.results.selection;
  REQUIRE(selection.has_value());
  REQUIRE(ui::TableSelect::count(testsupport::Required::of(selection)) == 2U);
}

TEST_CASE("UI: Ctrl+F goes to the search, which takes what is typed as words") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));

  // With no click: the search field takes the keys.
  viewer.find();
  viewer.type("line 4$");
  REQUIRE(viewer.state().search.entered.pattern == "line 4$");
  REQUIRE(!viewer.state().search.regex);
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase);
  }));
  // "$" ends a word here: "line" then a number that starts with 4, which are
  // 4, 40 to 49 and 400 to 499.
  REQUIRE(viewer.state().search.results.rowCount == 111U);
  REQUIRE(viewer.state().search.pattern.pattern ==
          SearchPattern::words("line 4$"));

  // As a regular expression it is the end of a line, and finds line 4.
  viewer.click(REGEX_BUTTON);
  REQUIRE(viewer.state().search.regex);
  viewer.click(SEARCH_FIELD);
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           i_state.search.results.rowCount == 1U;
  }));

  // Ctrl+F again selects what is in the field, so typing replaces it.
  viewer.find();
  viewer.type("line 5");
  REQUIRE(viewer.state().search.entered.pattern == "line 5");
}

TEST_CASE("UI: the right-click menu copies, and bookmarks one line") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));

  // One line: both groups.
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW}, MENU_COPY);
  REQUIRE(viewer.clipboard() == written(2U));
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + ROW}, MENU_BOOKMARK);
  REQUIRE(viewer.state().bookmarks.items.size() == 1U);
  REQUIRE(viewer.state().bookmarks.items[0].line.id.line == 1U);
  // Again: the item is there, and does nothing.
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + ROW}, MENU_BOOKMARK);
  REQUIRE(viewer.state().bookmarks.items.size() == 1U);
  viewer.press(ImGuiKey_Escape);

  // A right-click on another row, with the menu still up, moves the menu there.
  viewer.rightClick({FIRST_ROW.x, FIRST_ROW.y + ROW});
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 8.0F * ROW}, MENU_COPY);
  REQUIRE(viewer.clipboard() == written(8U));

  // Several lines: no bookmark.
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 4.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 6.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW}, MENU_FILE_NAMES);
  REQUIRE(viewer.state().bookmarks.items.size() == 1U);
  const std::string file = log.path().filename().string();
  REQUIRE(viewer.clipboard() == std::format("{0}\n{0}\n{0}", file));
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW}, MENU_COPY);
  REQUIRE(viewer.clipboard() ==
          written(4U) + "\n" + written(5U) + "\n" + written(6U));
}

TEST_CASE("UI: the time filter is entered in its panel, and cleared") {
  const Log log({}, true);
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click(TIME_BUTTON);
  const ImVec2 corner = Viewer::menuCorner();
  const auto inPanel = [&corner](const Point& i_at) {
    return Point{corner.x + i_at.x, corner.y + i_at.y};
  };
  viewer.click(inPanel(PANEL_FROM_CLOCK));
  viewer.type("9:05");
  CHECK(viewer.state().log.rows.rowCount == LINES);
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.shows(300U));
  CHECK(viewer.state().time.entered.from == TimeEntry{"11-29", "9:05"});

  // The list of days: the end, and the one day of the log.
  viewer.click(inPanel(PANEL_TO_DAY));
  const ImVec2 list = Viewer::menuCorner();
  REQUIRE(list.y > corner.y);
  viewer.click({list.x + 20.0F, list.y + 45.0F});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.time.applied.limits.to.has_value();
  }));
  CHECK(viewer.state().time.entered.to.day == "11-29");
  CHECK(viewer.wakesWhileIdle() == 0U);

  viewer.click(inPanel(PANEL_CLEAR));
  REQUIRE(viewer.shows(LINES));

  // The Apply button does what Enter does, also with seconds.
  viewer.click(inPanel(PANEL_FROM_CLOCK));
  viewer.type("9:05:30");
  viewer.click(inPanel(PANEL_APPLY));
  REQUIRE(viewer.shows(270U));
}

TEST_CASE("UI: a pasted timestamp fills the day and the time") {
  const Log log({}, true);
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click(TIME_BUTTON);
  const ImVec2 corner = Viewer::menuCorner();
  viewer.click({corner.x + PANEL_FROM_CLOCK.x, corner.y + PANEL_FROM_CLOCK.y});
  const auto paste = [&viewer] {
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    viewer.frames(2U);
    viewer.press(ImGuiKey_V);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    viewer.frames(3U);
  };
  const TimeEntry& from = viewer.state().time.entered.from;
  // As the menu copies it.
  ImGui::SetClipboardText("11-29 09:05:00.000");

  // After other text, it stays as it is pasted.
  viewer.type("8");
  paste();
  CHECK(from == TimeEntry{"", "811-29 09:05:00.000"});
  for (size_t left = from.clock.size(); left > 0U; --left) {
    viewer.press(ImGuiKey_Backspace);
  }
  REQUIRE(from.clock.empty());

  // Whitespace does not count as text.
  viewer.type(" ");
  paste();
  CHECK(from == TimeEntry{"11-29", "09:05:00.000"});
  CHECK(viewer.state().log.rows.rowCount == LINES);
  // The field shows the time alone: what is typed goes on from its end.
  viewer.press(ImGuiKey_Backspace);
  CHECK(from == TimeEntry{"11-29", "09:05:00.00"});
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.shows(300U));
}

TEST_CASE("UI: an entered time waits while the panel is closed") {
  const Log log({}, true);
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  const TimeState& time = viewer.state().time;
  viewer.click(TIME_BUTTON);
  const ImVec2 corner = Viewer::menuCorner();
  const Point clock{corner.x + PANEL_FROM_CLOCK.x,
                    corner.y + PANEL_FROM_CLOCK.y};
  const Point reset{corner.x + PANEL_RESET.x, corner.y + PANEL_RESET.y};
  viewer.click(clock);
  viewer.type("9:05");

  // Closed by a click in the log, and by Escape in the field.
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 3.0F * ROW});
  CHECK(ImGui::GetCurrentContext()->OpenPopupStack.empty());
  CHECK(time.entered.from.clock == "9:05");
  viewer.click(TIME_BUTTON);
  viewer.click(clock);
  viewer.press(ImGuiKey_End);
  viewer.type(":30");
  viewer.press(ImGuiKey_Escape);
  CHECK(ImGui::GetCurrentContext()->OpenPopupStack.empty());
  CHECK(time.entered.from.clock == "9:05:30");

  viewer.click(TIME_BUTTON);
  viewer.click(reset);
  CHECK(time.entered == TimeEntries{});
  CHECK_FALSE(TimeUpdate::isOn(time));
  CHECK(viewer.state().log.rows.rowCount == LINES);
}

TEST_CASE("UI: the right-click menu starts and ends the log at a line") {
  const Log log({}, true);
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW}, MENU_FROM_HERE);
  REQUIRE(viewer.shows(LINES - 2U));
  // Both ends are part of the log.
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 4.0F * ROW}, MENU_UP_TO_HERE);
  REQUIRE(viewer.shows(5U));
}

TEST_CASE("UI: the right-click menu shows the range of the selected lines") {
  const Log log({}, true);
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW});
  // The first line goes out of view, and out of the rows held.
  viewer.press(ImGuiKey_End);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.log.rows.firstHeld > 2U && !i_state.log.rows.pending;
  }));
  const Point last{FIRST_ROW.x, FIRST_ROW.y + 4.0F * ROW};
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.click(last);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
  const auto selection = viewer.state().log.rows.selection;
  const uint64_t count = selection ? ui::TableSelect::count(*selection) : 0U;
  REQUIRE(count > 100U);

  viewer.menu(last, MENU_RANGE);
  REQUIRE(viewer.shows(count));
  CHECK(viewer.state().time.applied.entries.from ==
        TimeEntry{"11-29", "09:00:02.000"});
}

TEST_CASE("UI: a range that ends in a line with no time cannot be shown") {
  const Log log;
  {
    std::ofstream out(log.path(), std::ios::binary);
    out << "11-29 09:00:00.000  1  2 I Even: line 0\n"
           "11-29 09:00:01.000  1  2 I Even: line 1\n"
           "not logcat\n";
  }
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(3U));
  viewer.click(FIRST_ROW);
  const Point last{FIRST_ROW.x, FIRST_ROW.y + 2.0F * ROW};
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.click(last);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
  viewer.menu(last, MENU_RANGE);
  // The item is there, and does nothing: the menu stays.
  CHECK_FALSE(ImGui::GetCurrentContext()->OpenPopupStack.empty());
  CHECK(viewer.state().time.entered == TimeEntries{});
  CHECK_FALSE(viewer.state().time.isAsking);
}

TEST_CASE("UI: the widget shows the time filter, and opens the full view") {
  const Log log({}, true);
  Viewer viewer(DEVICES_OFFERED, SHOWN_WIDGET);
  viewer.send(ToFiles{
      FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {log.path()})}});
  viewer.send(ToFiles{FilesOpenPressed{}});
  REQUIRE(viewer.shows(LINES));
  // After Logcat, Start, Full view and New window.
  constexpr Point CHIP{230.0F, 18.0F};
  viewer.click(CHIP);
  CHECK(viewer.fullViews() == 0U);
  viewer.send(ToTime{TimeLinePicked{TIME_SIDE_TO, "11-29", "09:00:09.000"}});
  REQUIRE(viewer.shows(10U));
  viewer.click(CHIP);
  CHECK(viewer.fullViews() == 1U);
}

TEST_CASE("UI: the right-click menu copies a field, and a filter") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 4.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
  viewer.click({FIRST_ROW.x, FIRST_ROW.y + 6.0F * ROW});
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);

  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW}, MENU_TAG_FILTER);
  REQUIRE(viewer.clipboard() == "(Even)|(Odd)");
  viewer.subMenu({FIRST_ROW.x, FIRST_ROW.y + 5.0F * ROW}, MENU_MORE_FIELDS,
                 MENU_PIDS);
  REQUIRE(viewer.clipboard() == "1\n1\n1");
  const auto* const done = std::get_if<CopyDone>(&viewer.state().copy.phase);
  REQUIRE(done != nullptr);
  REQUIRE(done->as == CopyAs{COPY_FIELD_PID});
}

TEST_CASE("UI: a bookmark goes to its line, greys out, and is removed") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.menu({FIRST_ROW.x, FIRST_ROW.y + ROW}, MENU_BOOKMARK);
  REQUIRE(viewer.state().bookmarks.items.size() == 1U);

  // Far from it, then back by the bookmark.
  viewer.click(FIRST_ROW);
  viewer.press(ImGuiKey_End);
  viewer.click(FIRST_BOOKMARK);
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return detail(i_state) == "line 1"; }));
  REQUIRE(viewer.state().log.rows.visible.first <= 1U);

  // Line 1 is not a warning.
  viewer.click(LEVEL_W);
  REQUIRE(viewer.shows(LINES / 3U));
  REQUIRE(viewer.state().bookmarks.items[0].hidden);
  viewer.click(FIRST_BOOKMARK);
  REQUIRE(viewer.state().log.rows.selection == std::nullopt);

  viewer.click(FIRST_BOOKMARK_REMOVE);
  REQUIRE(viewer.state().bookmarks.items.empty());
}

TEST_CASE("UI: a search result is bookmarked by its menu") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.click(REGEX_BUTTON);  // the pattern is a regular expression
  viewer.click(SEARCH_FIELD);
  viewer.type("line 4[0-9][0-9]$");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           !i_state.search.results.held.empty() &&
           !i_state.search.results.pending;
  }));
  const Point result{FIRST_RESULT.x, FIRST_RESULT.y + 2.0F * ROW};
  viewer.menu(result, MENU_BOOKMARK);
  REQUIRE(viewer.state().bookmarks.items.size() == 1U);
  REQUIRE(viewer.state().bookmarks.items[0].line.id.line == 402U);
  REQUIRE(viewer.wakesWhileIdle() == 0U);
}

TEST_CASE("UI: once settled, nothing asks to be drawn again") {
  const Log log;
  Viewer viewer;
  CAPTURE("nothing open");
  REQUIRE(viewer.wakesWhileIdle() == 0U);
  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  REQUIRE(viewer.wakesWhileIdle() == 0U);

  // A line selected, and the view at the last row, following.
  viewer.click(FIRST_ROW);
  viewer.press(ImGuiKey_End);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.log.rows.scroll.following && !i_state.log.rows.pending;
  }));
  REQUIRE(viewer.wakesWhileIdle() == 0U);

  // Search results, and a jump from one.
  viewer.click(REGEX_BUTTON);  // the pattern is a regular expression
  viewer.click(SEARCH_FIELD);
  viewer.type("line 4[0-9][0-9]$");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           !i_state.search.results.held.empty() &&
           !i_state.search.results.pending;
  }));
  REQUIRE(viewer.wakesWhileIdle() == 0U);
  viewer.click(FIRST_RESULT);
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return detail(i_state) == "line 400"; }));
  REQUIRE(viewer.wakesWhileIdle() == 0U);

  // A level button, which reloads and keeps the place.
  viewer.click(LEVEL_W);
  REQUIRE(viewer.shows(LINES / 3U));
  REQUIRE(viewer.wakesWhileIdle() == 0U);
}

TEST_CASE("UI: a list of a few rows, or none, settles too") {
  const Log log;
  Viewer viewer;
  REQUIRE(viewer.open(log));
  viewer.click(MESSAGE_FIELD);
  viewer.type("line 59[0-9]$");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.shows(10U));
  REQUIRE(viewer.wakesWhileIdle() == 0U);

  // Enter left the field.
  viewer.click(MESSAGE_FIELD);
  viewer.press(ImGuiKey_End);
  viewer.type(" and nothing");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.shows(0U));
  REQUIRE(viewer.wakesWhileIdle() == 0U);

  // A pattern that is not right changes no rows, and is not tried again.
  viewer.click(TAG_FIELD);
  viewer.type("(");
  viewer.frames(60U);
  REQUIRE(
      std::holds_alternative<FiltersRejected>(viewer.state().filters.phase));
  REQUIRE(viewer.wakesWhileIdle() == 0U);
}

// The rows of the stream, loaded and drawn.
bool streams(Viewer& o_viewer, const uint64_t i_rows) {
  return o_viewer.until([i_rows](const AppState& i_state) {
    return i_state.log.rows.rowCount == i_rows &&
           !i_state.log.rows.held.empty() && !i_state.log.rows.pending;
  });
}

std::string streamedLines(const uint32_t i_count) {
  std::string text;
  for (uint32_t line = 0U; line < i_count; ++line) {
    text += written(line) + "\n";
  }
  return text;
}

TEST_CASE("UI: a device chosen is streamed from, paused and stopped") {
  Viewer viewer(DEVICES_OFFERED);
  viewer.devices().tell({{{"abc", ports::DEVICE_STATUS_READY},
                          {"xyz", ports::DEVICE_STATUS_READY}},
                         std::nullopt});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.stream.devices.size() == 2U;
  }));
  // Of two, none is picked, and so nothing can start.
  viewer.click(STREAM_ACTION);
  REQUIRE_FALSE(StreamUpdate::isShown(viewer.state().stream));
  // As the hand-over gives it, from the menu bar.
  viewer.send(ToStream{DeviceChosen{"xyz"}});
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return i_state.stream.chosen == "xyz"; }));

  const auto device = viewer.devices().addLog();
  viewer.click(STREAM_ACTION);
  REQUIRE(StreamUpdate::isActive(viewer.state().stream));
  device->send(streamedLines(200U));
  REQUIRE(streams(viewer, 200U));
  CHECK(viewer.state().stream.serial == "xyz");
  CHECK(viewer.state().log.rows.scroll.following);

  viewer.click(PAUSE);
  CHECK_FALSE(viewer.state().log.rows.scroll.following);
  CHECK(StreamUpdate::isActive(viewer.state().stream));
  viewer.click(PAUSE);
  CHECK(viewer.state().log.rows.scroll.following);

  viewer.click(STREAM_ACTION);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<StreamStopped>(i_state.stream.phase);
  }));
  CHECK(viewer.state().log.rows.rowCount == 200U);
  CHECK(viewer.captures().content("logcat-1.log") == streamedLines(200U));
  CHECK(viewer.wakesWhileIdle() == 0U);
}

TEST_CASE("UI: the results of a search of a stream scroll, and fill in") {
  Viewer viewer(DEVICES_OFFERED);
  viewer.devices().tell({{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return StreamUpdate::canStart(i_state.stream);
  }));
  const auto device = viewer.devices().addLog();
  viewer.click(STREAM_ACTION);
  constexpr uint32_t BIG = 150000U;
  device->send(streamedLines(BIG));
  REQUIRE(streams(viewer, BIG));

  // The device goes on writing all the while, as a real one does.
  const auto busy = [&device] { device->send(streamedLines(20U)); };
  const auto held = [](const AppState& i_state) {
    const RowListState& rows = i_state.search.results;
    return !rows.pending && !rows.held.empty() &&
           rows.visible.first >= rows.firstHeld &&
           rows.visible.first + rows.visible.count <=
               rows.firstHeld + rows.held.size();
  };

  viewer.click(SEARCH_FIELD);
  viewer.type("Odd");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([&busy](const AppState& i_state) {
    busy();
    return i_state.search.results.rowCount >= BIG / 2U &&
           !i_state.search.results.held.empty() &&
           !i_state.search.results.pending;
  }));

  const RowListState& results = viewer.state().search.results;
  CAPTURE(results.rowCount, results.firstHeld, results.held.size(),
          results.visible.first, results.visible.count,
          results.scroll.position.row);
  busy();
  viewer.wheel(FIRST_RESULT, -10.0F);
  busy();
  REQUIRE(viewer.until([&busy](const AppState& i_state) {
    busy();
    return i_state.search.results.scroll.position.row > 0U;
  }));
  const uint64_t top = viewer.state().search.results.scroll.position.row;
  CAPTURE(top);
  REQUIRE(viewer.until([&](const AppState& i_state) {
    busy();
    return held(i_state);
  }));
  viewer.wheel(FIRST_RESULT, -200.0F);
  REQUIRE(viewer.until([&busy, top](const AppState& i_state) {
    busy();
    return i_state.search.results.scroll.position.row > top + 100U;
  }));
  REQUIRE(viewer.until([&](const AppState& i_state) {
    busy();
    return held(i_state);
  }));
}

TEST_CASE("UI: the log of a running stream is saved, and not before") {
  Viewer viewer(DEVICES_OFFERED);
  viewer.startVolumes();
  viewer.devices().tell({{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return StreamUpdate::canStart(i_state.stream);
  }));
  // No stream is running: the button is off.
  viewer.desk().willSaveTo(std::filesystem::path("/out/mine.log"));
  viewer.click(SAVE_BUTTON);
  REQUIRE(viewer.desk().saved().empty());
  REQUIRE(std::holds_alternative<SaveIdle>(viewer.state().save.phase));

  const auto device = viewer.devices().addLog();
  viewer.click(STREAM_ACTION);
  device->send(streamedLines(50U));
  REQUIRE(streams(viewer, 50U));
  viewer.click(SAVE_BUTTON);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return std::holds_alternative<SaveSaved>(i_state.save.phase);
  }));
  // The capture, under its own name, to the file named.
  REQUIRE(viewer.desk().saved().size() == 1U);
  CHECK(viewer.desk().saved().front().filename() == "logcat-1.log");
  CHECK(viewer.desk().suggested() == "logcat-1.log");
  CHECK(viewer.desk().savedTo() == std::filesystem::path("/out/mine.log"));
  CHECK(std::get<SaveSaved>(viewer.state().save.phase).bytes == 4321U);

  // A choice given up saves nothing more.
  viewer.desk().willSaveTo(std::nullopt);
  viewer.click(SAVE_BUTTON);
  CHECK(std::holds_alternative<SaveIdle>(viewer.state().save.phase));
}

TEST_CASE("UI: devices that cannot be reached can be tried again") {
  Viewer viewer(DEVICES_OFFERED);
  viewer.devices().tell(
      {{}, base::Error{base::ERROR_CODE_IO, "adb was not found"}});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.stream.devicesError.has_value();
  }));

  viewer.click(STREAM_ACTION);

  CHECK(viewer.until([&viewer](const AppState&) {
    return viewer.devices().retryCount() == 1U;
  }));
}

TEST_CASE("UI: opening files takes the place of a stream") {
  const Log log;
  Viewer viewer(DEVICES_OFFERED);
  viewer.devices().tell({{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return StreamUpdate::canStart(i_state.stream);
  }));
  const auto device = viewer.devices().addLog();
  viewer.click(STREAM_ACTION);
  device->send(streamedLines(10U));
  REQUIRE(streams(viewer, 10U));

  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));

  CHECK_FALSE(StreamUpdate::isShown(viewer.state().stream));
  CHECK(viewer.until(
      [&device](const AppState&) { return device->isCancelled(); }));
}

}  // namespace
}  // namespace iv::logcat

namespace iv::logcat {
namespace {

// In the widget: the first row of the log, under the toolbar and the header.
constexpr Point WIDGET_FIRST_ROW{600.0F, 78.0F};

// Clicks along the toolbar until a text field has the keyboard: the first is
// PID.
bool focusFirstField(Viewer& o_viewer) {
  for (uint32_t step = 0U; step < 70U; ++step) {
    const float x = 200.0F + 10.0F * static_cast<float>(step);
    o_viewer.click({x, 20.0F});
    if (ImGui::IsAnyItemActive()) {
      return true;
    }
  }
  return false;
}

// A stream of 200 lines, started on a device.
std::shared_ptr<FakeLog> streaming(Viewer& o_viewer) {
  o_viewer.devices().tell(
      {{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  REQUIRE(o_viewer.until([](const AppState& i_state) {
    return i_state.stream.devices.size() == 1U;
  }));
  o_viewer.send(ToStream{DeviceChosen{"abc"}});
  auto device = o_viewer.devices().addLog();
  o_viewer.send(ToStream{StreamStartPressed{}});
  REQUIRE(StreamUpdate::isActive(o_viewer.state().stream));
  device->send(streamedLines(200U));
  REQUIRE(streams(o_viewer, 200U));
  return device;
}

}  // namespace

TEST_CASE("Widget: the right-click menu has copies only, and Ctrl+C copies") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_WIDGET);
  const auto device = streaming(viewer);

  // Where the bookmark item would be: nothing is there to bookmark with.
  viewer.menu({WIDGET_FIRST_ROW.x, WIDGET_FIRST_ROW.y + ROW}, MENU_BOOKMARK);
  CHECK(viewer.state().bookmarks.items.empty());
  viewer.press(ImGuiKey_Escape);

  viewer.menu({WIDGET_FIRST_ROW.x, WIDGET_FIRST_ROW.y + 2.0F * ROW}, MENU_COPY);
  CHECK_FALSE(viewer.clipboard().empty());

  viewer.click({WIDGET_FIRST_ROW.x, WIDGET_FIRST_ROW.y + 5.0F * ROW});
  viewer.desk().clearClipboard();
  viewer.copy();
  CHECK_FALSE(viewer.clipboard().empty());
  CHECK(viewer.state().bookmarks.items.empty());
}

TEST_CASE("Widget: the quick filter applies once typing pauses") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_WIDGET);
  const auto device = streaming(viewer);
  REQUIRE(focusFirstField(viewer));
  viewer.type("1");
  // Not at once: typing may go on.
  CHECK_FALSE(viewer.state().filters.applied.quick.pid.has_value());
  viewer.frames(40U);  // two thirds of a second
  viewer.frames(5U);
  CHECK(viewer.state().filters.applied.quick.pid.has_value());
}

// In the widget toolbar, right of Start: Full view, New window, then the chip.
// Clicks along that part of the row, left to right, until i_done.
template <class Done>
void clickAlong(Viewer& o_viewer, const Done& i_done) {
  for (uint32_t step = 0U; step < 29U && !i_done(); ++step) {
    const float x = 146.0F + 6.0F * static_cast<float>(step);
    o_viewer.click({x, 20.0F});
  }
}

TEST_CASE("Widget: New window gives the ticket of the stream") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_WIDGET);
  // Nothing to fork yet: Full view is on, and New window is off.
  clickAlong(viewer, [&viewer] { return viewer.fullViews() > 0U; });
  CHECK(viewer.fullViews() > 0U);
  const uint32_t before = viewer.fullViews();
  clickAlong(viewer, [] { return false; });
  CHECK(viewer.desk().tickets.empty());

  const auto device = streaming(viewer);
  clickAlong(viewer, [&viewer] { return !viewer.desk().tickets.empty(); });
  REQUIRE(viewer.desk().tickets.size() == 1U);
  const auto ticket = ForkTicket::decode(viewer.desk().tickets.front());
  REQUIRE(ticket.has_value());
  CHECK(ticket.value_or(ForkTicket{}).serial == "abc");
  CHECK(ticket.value_or(ForkTicket{}).capture ==
        viewer.state().stream.file.path);
  CHECK(viewer.fullViews() > before);
  // Stop was not hit on the way.
  CHECK(StreamUpdate::isActive(viewer.state().stream));
}

TEST_CASE("Widget: a chip tells the filters of the list, and opens them") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_WIDGET);
  const auto device = streaming(viewer);
  FilterItem item;
  item.filter.when.tag = TextMatch{"Odd", false};
  viewer.send(ToFilters{FilterAdded{item}});
  viewer.send(ToFilters{FiltersApplyPressed{}});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.filters.applied.filters.size() == 1U;
  }));
  clickAlong(viewer, [&viewer] { return viewer.filterViews() > 0U; });
  CHECK(viewer.filterViews() == 1U);
  CHECK(StreamUpdate::isActive(viewer.state().stream));
}

TEST_CASE("UI: Start is first, and New window is under it") {
  Viewer viewer(DEVICES_OFFERED);
  viewer.devices().tell({{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  REQUIRE(viewer.until([](const AppState& i_state) {
    return StreamUpdate::canStart(i_state.stream);
  }));
  const auto device = viewer.devices().addLog();
  viewer.click(STREAM_ACTION);
  REQUIRE(StreamUpdate::isActive(viewer.state().stream));
  device->send(streamedLines(20U));
  REQUIRE(streams(viewer, 20U));

  viewer.click(NEW_WINDOW);
  REQUIRE(viewer.desk().tickets.size() == 1U);
  CHECK(ForkTicket::decode(viewer.desk().tickets.front()).has_value());
  CHECK(StreamUpdate::isActive(viewer.state().stream));
}

}  // namespace iv::logcat

namespace iv::logcat {
namespace {

// The standalone window has the menu bar above the logcat view.
constexpr float MENU_BAR = 40.0F;
constexpr Point WINDOW_START{STREAM_ACTION.x, STREAM_ACTION.y + MENU_BAR};

// Two ready devices, for the log and for its menu bar.
void twoDevices(Viewer& o_viewer) {
  const ports::DeviceSnapshot snapshot{{{"abc", ports::DEVICE_STATUS_READY},
                                        {"xyz", ports::DEVICE_STATUS_READY}},
                                       std::nullopt};
  o_viewer.devices().tell(snapshot);
  o_viewer.toBar(menubar::DevicesChanged{snapshot});
  REQUIRE(o_viewer.until([](const AppState& i_state) {
    return i_state.stream.devices.size() == 2U;
  }));
}

// Clicks the button of the open dialog, from its right end: Yes is the last,
// No is before it.
void answer(Viewer& o_viewer, const bool i_yes) {
  const ImGuiWindow* const dialog = Viewer::dialog();
  REQUIRE(dialog != nullptr);
  const float yes = dialog->Pos.x + dialog->Size.x - 16.0F - 36.0F;
  o_viewer.click({i_yes ? yes : yes - 72.0F - 8.0F,
                  dialog->Pos.y + dialog->Size.y - 16.0F - 12.0F});
}

}  // namespace

TEST_CASE("Window: the menu bar chooses the device, and Start streams") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_STANDALONE);
  twoDevices(viewer);
  viewer.toBar(menubar::DevicePicked{"xyz"});
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return i_state.stream.chosen == "xyz"; }));
  const auto device = viewer.devices().addLog();
  viewer.click(WINDOW_START);
  REQUIRE(StreamUpdate::isActive(viewer.state().stream));
  CHECK(viewer.state().stream.serial == "xyz");
  CHECK(viewer.until(
      [&viewer](const AppState&) { return viewer.bar().active.test(0U); }));
}

TEST_CASE("Window: a change of device during a stream asks first") {
  Viewer viewer(DEVICES_OFFERED, SHOWN_STANDALONE);
  twoDevices(viewer);
  viewer.toBar(menubar::DevicePicked{"abc"});
  REQUIRE(viewer.until(
      [](const AppState& i_state) { return i_state.stream.chosen == "abc"; }));
  const auto first = viewer.devices().addLog();
  viewer.click(WINDOW_START);
  REQUIRE(StreamUpdate::isActive(viewer.state().stream));
  first->send(streamedLines(20U));
  REQUIRE(streams(viewer, 20U));
  REQUIRE(viewer.until(
      [&viewer](const AppState&) { return viewer.bar().active.test(0U); }));

  SECTION("No changes nothing") {
    viewer.toBar(menubar::DevicePicked{"xyz"});
    REQUIRE(viewer.bar().pending == std::optional<std::string>("xyz"));
    answer(viewer, false);
    CHECK_FALSE(viewer.bar().pending.has_value());
    CHECK(viewer.bar().chosen == std::optional<std::string>("abc"));
    CHECK(StreamUpdate::isActive(viewer.state().stream));
    CHECK(viewer.state().stream.serial == "abc");
  }
  SECTION("Yes stops the stream, and Start streams from the new device") {
    viewer.toBar(menubar::DevicePicked{"xyz"});
    answer(viewer, true);
    REQUIRE(viewer.until([](const AppState& i_state) {
      return std::holds_alternative<StreamStopped>(i_state.stream.phase) &&
             i_state.stream.chosen == "xyz";
    }));
    // The log stays, and nothing starts by itself.
    CHECK(viewer.state().log.rows.rowCount == 20U);
    CHECK_FALSE(StreamUpdate::isActive(viewer.state().stream));
    const auto second = viewer.devices().addLog();
    viewer.click(WINDOW_START);
    REQUIRE(StreamUpdate::isActive(viewer.state().stream));
    CHECK(viewer.state().stream.serial == "xyz");
  }
}

TEST_CASE("UI: files are dropped on the log, and not on the search results") {
  const Log log;
  Viewer viewer;
  const DropPoint row{FIRST_ROW.x, FIRST_ROW.y};
  const DropPoint result{FIRST_RESULT.x, FIRST_RESULT.y};
  // With nothing open, the log takes all the height.
  CHECK(testsupport::Required::of(viewer.dropZone()).contains(row));
  CHECK(testsupport::Required::of(viewer.dropZone()).contains(result));
  CHECK_FALSE(testsupport::Required::of(viewer.dropZone())
                  .contains({OPEN_FILES.x, OPEN_FILES.y}));
  CHECK_FALSE(testsupport::Required::of(viewer.dropZone())
                  .contains({ADD_FILTER.x, ADD_FILTER.y}));

  REQUIRE(viewer.open(log));
  REQUIRE(viewer.shows(LINES));
  viewer.click(SEARCH_FIELD);
  viewer.type("line");
  viewer.press(ImGuiKey_Enter);
  REQUIRE(viewer.until([](const AppState& i_state) {
    return i_state.search.results.rowCount == LINES;
  }));
  CHECK(testsupport::Required::of(viewer.dropZone()).contains(row));
  CHECK_FALSE(testsupport::Required::of(viewer.dropZone()).contains(result));
}

}  // namespace iv::logcat
