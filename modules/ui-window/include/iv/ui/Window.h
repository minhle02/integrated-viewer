#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>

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
  // The bytes of a font file, whose letters are added to the default font's.
  // Empty for none. They are not copied, so they must stay as long as the
  // window does.
  std::span<const std::byte> extraFont;
};

// The window, its renderer and the Dear ImGui frame. The renderer is SDL's,
// over the system's own graphics: Metal on macOS. It draws only when there is
// something new: input, a wake, or a blinking text cursor.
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
  bool frame(const std::function<void()>& i_draw);

  // Draws one frame and writes it to a PNG file.
  std::expected<void, base::Error> saveFrame(
      const std::function<void()>& i_draw, const std::filesystem::path& i_path);

  // Makes frame() draw again. It may be called from any thread.
  std::function<void()> waker() const;

 private:
  Window() = default;

  std::expected<void, base::Error> open(const WindowSettings& i_settings);
  void waitForWork();
  void handle(const SDL_Event& i_event);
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
  // What the input method is composing, as UTF-8.
  std::string m_composition;
};

}  // namespace iv::ui
