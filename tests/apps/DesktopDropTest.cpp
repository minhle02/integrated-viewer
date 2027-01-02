// Files and folders dropped on a hidden window, with the events that SDL sends
// for a drag of the system.

#include <SDL3/SDL.h>
#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "DesktopDrop.h"
#include "InlineExecutor.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Window.h"

namespace iv::desktop {
namespace {

constexpr logcat::DropZone ZONE{50.0F, 50.0F, 150.0F, 150.0F};
constexpr float INSIDE = 100.0F;
constexpr float OUTSIDE = 10.0F;

// A folder of the disk, with a file whose name is Korean.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-drop-{}", std::random_device{}())) {
    std::filesystem::create_directories(m_path / "logs");
    std::ofstream(file()) << "a line\n";
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }
  std::filesystem::path file() const { return m_path / u8"로그.log"; }
  std::filesystem::path folder() const { return m_path / "logs"; }
  std::filesystem::path gone() const { return m_path / "gone.log"; }

 private:
  std::filesystem::path m_path;
};

std::string utf8(const std::filesystem::path& i_path) {
  const std::u8string text = i_path.u8string();
  return {text.begin(), text.end()};
}

// A hidden window with a log that takes drops in ZONE, unless told otherwise.
class Rig {
 public:
  Rig() {
    ui::WindowSettings settings;
    settings.title = "drop";
    settings.width = 200U;
    settings.height = 200U;
    settings.visible = false;
    auto made = ui::Window::create(settings);
    REQUIRE(made.has_value());
    m_window = std::move(*made);
    const ui::FontRef face{ImGui::GetIO().Fonts->AddFontDefault(), 13.0F};
    m_look.fonts = {face, face, face, face};
    drop = std::make_unique<DesktopDrop>(
        *m_window, pool,
        [this](logcat::AppMsg i_msg) { sent.push_back(std::move(i_msg)); },
        [this] { ++tabs; });
    frame();
  }

  // Draws one frame, whether anything happened or not.
  void frame() {
    m_window->waker()();
    REQUIRE(m_window->frame([this] {
      if (ui::Dialog::begin({.id = "question", .open = dialog}, m_look)
              .visible) {
        ui::Dialog::end();
      }
      drop->draw(zone, m_look);
    }));
  }

  void dragTo(const float i_at) {
    push(SDL_EVENT_DROP_BEGIN);
    push(SDL_EVENT_DROP_POSITION, i_at);
    frame();
  }

  // Lets go of these at i_at.
  void dropAt(const float i_at,
              const std::vector<std::filesystem::path>& i_paths) {
    dragTo(i_at);
    std::vector<std::string> names;
    names.reserve(i_paths.size());
    for (const std::filesystem::path& path : i_paths) {
      names.push_back(utf8(path));
    }
    for (const std::string& name : names) {
      push(SDL_EVENT_DROP_FILE, i_at, name.c_str());
    }
    push(SDL_EVENT_DROP_COMPLETE, i_at);
    frame();
    frame();  // the answer of the pool
  }

  static void push(const SDL_EventType i_type, const float i_at = 0.0F,
                   const char* const i_data = nullptr) {
    SDL_Event event{};
    event.type = i_type;
    event.drop.x = i_at;
    event.drop.y = i_at;
    event.drop.data = i_data;
    REQUIRE(SDL_PushEvent(&event));
  }

  // The files that the log was told of, or nullptr.
  const std::vector<ports::FileRef>* files() const {
    for (const logcat::AppMsg& msg : sent) {
      if (const auto* const to = std::get_if<logcat::ToFiles>(&msg)) {
        const auto* const chosen = std::get_if<logcat::FilesChosen>(&to->msg);
        return chosen == nullptr ? nullptr : &chosen->files;
      }
    }
    return nullptr;
  }
  const std::vector<std::filesystem::path>* folders() const {
    for (const logcat::AppMsg& msg : sent) {
      if (const auto* const to = std::get_if<logcat::ToExplorer>(&msg)) {
        const auto* const dropped =
            std::get_if<logcat::FoldersDropped>(&to->msg);
        return dropped == nullptr ? nullptr : &dropped->paths;
      }
    }
    return nullptr;
  }

  ui::Window& window() { return *m_window; }

  logcat::InlineExecutor pool;
  std::optional<logcat::DropZone> zone = ZONE;
  bool dialog = false;
  std::vector<logcat::AppMsg> sent;
  uint32_t tabs = 0U;

 private:
  std::unique_ptr<ui::Window> m_window;
  ui::Look m_look;

 public:
  std::unique_ptr<DesktopDrop> drop;  // it goes before the window
};

}  // namespace

TEST_CASE("DesktopDrop: files dropped on the log are chosen") {
  const Folder disk;
  Rig rig;
  rig.dropAt(INSIDE, {disk.file(), disk.gone()});
  REQUIRE(rig.files() != nullptr);
  // A file that is not there is a file: its load says why it cannot be read.
  CHECK(*rig.files() ==
        std::vector<ports::FileRef>{{ports::VOLUME_ID_FILES, disk.file()},
                                    {ports::VOLUME_ID_FILES, disk.gone()}});
  CHECK(rig.sent.size() == 1U);
  CHECK(rig.tabs == 0U);
  CHECK_FALSE(rig.window().dragAt());
}

TEST_CASE("DesktopDrop: a folder goes to the explorer, and shows its tab") {
  const Folder disk;
  Rig rig;
  SECTION("alone") {
    rig.dropAt(INSIDE, {disk.folder()});
    CHECK(rig.files() == nullptr);
  }
  SECTION("with a file, which is chosen") {
    rig.dropAt(INSIDE, {disk.folder(), disk.file()});
    REQUIRE(rig.files() != nullptr);
    CHECK(rig.files()->size() == 1U);
  }
  REQUIRE(rig.folders() != nullptr);
  CHECK(*rig.folders() == std::vector<std::filesystem::path>{disk.folder()});
  CHECK(rig.tabs == 1U);
}

TEST_CASE("DesktopDrop: a drop that the log does not accept does nothing") {
  const Folder disk;
  Rig rig;
  SECTION("beside the log") { rig.dropAt(OUTSIDE, {disk.file()}); }
  SECTION("while the log takes none") {
    rig.zone.reset();
    rig.dropAt(INSIDE, {disk.file()});
  }
  SECTION("while a dialog is open") {
    rig.dialog = true;
    rig.frame();
    rig.dropAt(INSIDE, {disk.file()});
  }
  SECTION("with no file, such as text") {
    rig.dragTo(INSIDE);
    CHECK(rig.window().dragAt());
    Rig::push(SDL_EVENT_DROP_TEXT, INSIDE, "text");
    Rig::push(SDL_EVENT_DROP_COMPLETE, INSIDE);
    rig.frame();
    CHECK_FALSE(rig.window().dragAt());
  }
  SECTION("when a load starts before the disk answers") {
    rig.pool.hold();
    rig.dropAt(INSIDE, {disk.file()});
    CHECK(rig.pool.waitingCount() == 1U);
    rig.zone.reset();
    rig.frame();
    rig.pool.release();
    rig.frame();
  }
  CHECK(rig.sent.empty());
  CHECK(rig.tabs == 0U);
}

}  // namespace iv::desktop
