#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"

// SDL's types, so that users of this header do not need SDL.
struct SDL_Window;
struct SDL_Renderer;
union SDL_Event;

namespace iv::ui {

struct WindowSettings {
  std::string title;
  uint32_t width = 1280U;
  uint32_t height = 800U;
  // A hidden window still draws, which is enough to save a frame to a file.
  bool visible = true;
  // The window takes the whole page, in a browser. Ignored elsewhere.
  bool fillPage = false;
};

// A place in the window, in its units.
struct WindowPlace {
  float x = 0.0F;
  float y = 0.0F;
};

// Files and folders of the system that the user dropped on the window.
struct WindowDrop {
  WindowPlace at;
  std::vector<std::filesystem::path> paths;
};

class DropCollector;

// The window, its renderer and the Dear ImGui frame. The renderer is SDL's,
// over the system's own graphics: Metal on macOS, WebGL in a browser. It draws
// only when there is something new: input, a wake, or a blinking text cursor.
//
// It also draws the text an input method is still composing, such as a Korean
// syllable, which neither SDL nor Dear ImGui shows.
//
// A process has at most one, and all calls but the waker's are made from the
// thread that created it.
class Window {
 public:
  static std::expected<std::unique_ptr<Window>, base::Error> create(
      const WindowSettings& i_settings);

  ~Window();

  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  Window(Window&&) = delete;
  Window& operator=(Window&&) = delete;

  // Waits until there is something to do, then draws one frame with i_draw.
  // False once the user has closed the window, and then nothing is drawn.
  //
  // In a browser nothing may wait: it is called once per animation frame, and
  // returns at once, drawing nothing, while there is nothing to do.
  bool frame(const std::function<void()>& i_draw);

  // Draws one frame and writes it to a PNG file.
  std::expected<void, base::Error> saveFrame(
      const std::function<void()>& i_draw, const std::filesystem::path& i_path);

  // Makes frame() draw again. It may be called from any thread.
  std::function<void()> waker() const;

  // SDL's renderer, for what draws pictures of its own, such as YuvTexture.
  // Only for as long as the window lives.
  SDL_Renderer* renderer() const { return m_renderer; }

  using FilesChosen = std::function<void(std::vector<std::filesystem::path>)>;

  // Shows the system's chooser of files, several at once, and returns without
  // waiting. i_done is called once, on this thread, during a later frame(),
  // with none if the choice was given up.
  void chooseFiles(FilesChosen i_done);

  using FileNamed = std::function<void(std::optional<std::filesystem::path>)>;

  // Shows the system's dialog for naming a file to write, which starts with
  // i_suggestedName, and returns without waiting. The system asks about
  // replacing a file that is there. i_done is called once, on this thread,
  // during a later frame(), with none if the choice was given up. Not in a
  // browser.
  void saveFile(const std::string& i_suggestedName, FileNamed i_done);

  using FolderChosen =
      std::function<void(std::optional<std::filesystem::path>)>;

  // Shows the system's chooser of a folder, and returns without waiting.
  // i_done is called once, on this thread, during a later frame(), with none if
  // the choice was given up. Not in a browser.
  void chooseFolder(FolderChosen i_done);

  using Dropped = std::function<void(WindowDrop)>;

  // Calls i_dropped on this thread, during a later frame() and before it draws,
  // for each drop of files or folders. Empty: for none. In a browser it is not
  // called: see platform::BrowserFileDrop.
  void onDrop(Dropped i_dropped);

  // Where something from outside is dragged over the window, or nothing while
  // nothing is. The system does not say what it is. Not in a browser.
  std::optional<WindowPlace> dragAt() const;

  // Hands a task to this thread, which runs it during a later frame(), and
  // wakes the window. The function it returns may be called from any thread,
  // and after the window is gone, when the task is dropped.
  std::function<void(std::function<void()>)> poster() const;

  // Puts UTF-8 text on the clipboard. A browser may refuse, if the page does
  // not have the focus.
  void setClipboard(const std::string& i_text);

  // Opens a URL in the browser of the system. Not in a browser.
  static std::expected<void, base::Error> openUrl(const std::string& i_url);

  // Makes the next frame() draw within this long even if nothing happens.
  // Call it after a frame(), for that one wait.
  void redrawWithin(const uint32_t i_milliseconds);

  // Whether the system is set to a dark mode. True also where it does not say.
  // A change of it makes frame() draw again.
  bool systemPrefersDark() const;

 private:
  // What other threads hand to this one. Shared, so that an answer that comes
  // after the window is gone finds somewhere to go.
  struct Inbox;

  Window();

  std::expected<void, base::Error> open(const WindowSettings& i_settings);
  // What differs by platform, in WindowDesktop.cpp and web/WindowWeb.cpp.
  void setUpPlatform();
  // Takes in what has happened. Returns false if there is nothing to draw,
  // which only a browser does: elsewhere it waits until there is.
  bool waitForWork();
  // Runs what has been handed over, such as the answer of a chooser.
  void runInbox();
  void handle(const SDL_Event& i_event);
  // A line in the log about how the window and its pixels stand: for finding
  // out why a window looks blurry on one of several displays.
  void logScale(const char* i_why) const;
  // Draws a frame without showing it.
  void render(const std::function<void()>& i_draw);
  void drawComposition();

  SDL_Window* m_window = nullptr;
  SDL_Renderer* m_renderer = nullptr;
  bool m_sdlStarted = false;
  bool m_inputStarted = false;
  bool m_rendererStarted = false;
  bool m_closed = false;
  uint32_t m_wakeEvent = 0U;
  // Frames still to draw before waiting again.
  uint32_t m_framesLeft = 0U;
  // After the window moves to a display of another scale: frames to draw a
  // little later, in case the system has not told the whole of it at once.
  uint32_t m_lateRedraws = 0U;
  // What the input method is composing, as UTF-8.
  std::string m_composition;
  std::shared_ptr<Inbox> m_inbox;
  std::unique_ptr<DropCollector> m_drag;
  Dropped m_dropped;
  std::optional<uint32_t> m_redrawWithin;
  // In a browser, which cannot sleep: when to draw even if nothing happens, and
  // when a frame was last drawn, both in SDL's milliseconds.
  std::optional<uint64_t> m_redrawAt;
  uint64_t m_drawnAt = 0U;
};

}  // namespace iv::ui
