#include "iv/ui/Window.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui_internal.h>  // for where the text cursor is

#include <algorithm>
#include <mutex>
#include <string_view>
#include <utility>

#include "DropCollector.h"
#include "WindowTiming.h"
#include "iv/base/Log.h"

namespace iv::ui {

struct Window::Inbox {
  std::mutex mutex;
  std::vector<std::function<void()>> tasks;
  uint32_t wakeEvent = 0U;
};

namespace {

// Dear ImGui needs a few frames to settle after something happens.
constexpr uint32_t SETTLE_FRAMES = 3U;

std::unexpected<base::Error> failure(const std::string_view i_what) {
  return std::unexpected(base::Error{
      base::ERROR_CODE_UNKNOWN, std::string(i_what) + ": " + SDL_GetError()});
}

// SDL and Dear ImGui take file names as UTF-8, on Windows too.
std::string utf8(const std::filesystem::path& i_path) {
  const std::u8string name = i_path.u8string();
  return {name.begin(), name.end()};
}

// Safe from any thread. It fails only if the window is gone, and then there is
// nobody to wake.
void wake(const uint32_t i_eventType) {
  SDL_Event event{};
  event.type = i_eventType;
  SDL_PushEvent(&event);
}

}  // namespace

std::expected<std::unique_ptr<Window>, base::Error> Window::create(
    const WindowSettings& i_settings) {
  // Not make_unique, since the constructor is private. A window that fails to
  // open is destroyed here, which releases what it had got so far.
  std::unique_ptr<Window> window(new Window());
  const auto opened = window->open(i_settings);
  if (!opened) {
    return std::unexpected(opened.error());
  }
  return window;
}

Window::Window() : m_drag(std::make_unique<DropCollector>()) {}

std::expected<void, base::Error> Window::open(
    const WindowSettings& i_settings) {
  // Tells SDL that this program draws the composed text itself, so that the
  // system does not show it a second time.
  SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return failure("cannot start SDL");
  }
  m_sdlStarted = true;

  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (!i_settings.visible) {
    flags |= SDL_WINDOW_HIDDEN;
  }
  if (i_settings.fillPage) {
    flags |= SDL_WINDOW_FILL_DOCUMENT;
  }
  m_window = SDL_CreateWindow(i_settings.title.c_str(),
                              static_cast<int>(i_settings.width),
                              static_cast<int>(i_settings.height), flags);
  if (m_window == nullptr) {
    return failure("cannot create the window");
  }
  // No name: SDL picks the best one the system has.
  m_renderer = SDL_CreateRenderer(m_window, nullptr);
  if (m_renderer == nullptr) {
    return failure("cannot create the renderer");
  }
  // Waits for the display, which a hidden window has no use for.
  SDL_SetRenderVSync(m_renderer, i_settings.visible ? 1 : 0);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  // Nothing is stored between runs yet, so Dear ImGui writes no file.
  ImGui::GetIO().IniFilename = nullptr;

  m_inputStarted = ImGui_ImplSDL3_InitForSDLRenderer(m_window, m_renderer);
  m_rendererStarted = ImGui_ImplSDLRenderer3_Init(m_renderer);
  if (!m_inputStarted || !m_rendererStarted) {
    return failure("cannot start Dear ImGui");
  }
  setUpPlatform();  // after Dear ImGui's backend, whose settings it replaces
  IV_LOG_INFO("renderer {}", SDL_GetRendererName(m_renderer) != nullptr
                                 ? SDL_GetRendererName(m_renderer)
                                 : "unknown");
  logScale("opened");
  m_wakeEvent = SDL_RegisterEvents(1);
  m_inbox = std::make_shared<Inbox>();
  m_inbox->wakeEvent = m_wakeEvent;
  m_framesLeft = SETTLE_FRAMES;
  return {};
}

Window::~Window() {
  if (m_rendererStarted) {
    ImGui_ImplSDLRenderer3_Shutdown();
  }
  if (m_inputStarted) {
    ImGui_ImplSDL3_Shutdown();
  }
  if (ImGui::GetCurrentContext() != nullptr) {
    ImGui::DestroyContext();
  }
  if (m_renderer != nullptr) {
    SDL_DestroyRenderer(m_renderer);
  }
  if (m_window != nullptr) {
    SDL_DestroyWindow(m_window);
  }
  if (m_sdlStarted) {
    SDL_Quit();
  }
}

bool Window::frame(const std::function<void()>& i_draw) {
  const bool draws = waitForWork();
  if (m_closed) {
    return false;
  }
  if (!draws) {
    return true;
  }
  runInbox();
  render(i_draw);
  SDL_RenderPresent(m_renderer);
  return true;
}

std::expected<void, base::Error> Window::saveFrame(
    const std::function<void()>& i_draw, const std::filesystem::path& i_path) {
  runInbox();
  render(i_draw);
  // Read before it is shown, since it is gone afterwards.
  SDL_Surface* const picture = SDL_RenderReadPixels(m_renderer, nullptr);
  SDL_RenderPresent(m_renderer);
  if (picture == nullptr) {
    return failure("cannot read the frame");
  }
  const bool saved = SDL_SavePNG(picture, utf8(i_path).c_str());
  SDL_DestroySurface(picture);
  if (!saved) {
    return failure("cannot save the picture");
  }
  return {};
}

bool Window::systemPrefersDark() const {
  return SDL_GetSystemTheme() != SDL_SYSTEM_THEME_LIGHT;
}

std::function<void()> Window::waker() const {
  return [type = m_wakeEvent] { wake(type); };
}

void Window::chooseFiles(FilesChosen i_done) {
  // Handed to SDL, and taken back by the callback, which it calls once.
  struct Choice {
    std::shared_ptr<Inbox> inbox;
    FilesChosen done;
  };
  auto choice = std::make_unique<Choice>(m_inbox, std::move(i_done));
  // SDL's types, `int` among them. It may call this on another thread.
  const auto chosen = [](void* const i_choice, const char* const* i_files,
                         const int /*i_filter*/) {
    const std::unique_ptr<Choice> taken(static_cast<Choice*>(i_choice));
    std::vector<std::filesystem::path> paths;
    for (const char* const* file = i_files; file != nullptr && *file != nullptr;
         ++file) {
      // SDL gives names as UTF-8, on Windows too.
      paths.emplace_back(reinterpret_cast<const char8_t*>(*file));
    }
    {
      const std::lock_guard lock(taken->inbox->mutex);
      taken->inbox->tasks.emplace_back(
          [done = std::move(taken->done), paths = std::move(paths)] {
            done(paths);
          });
    }
    wake(taken->inbox->wakeEvent);
  };
  SDL_ShowOpenFileDialog(chosen, choice.release(), m_window, nullptr, 0,
                         nullptr, true);
}

void Window::saveFile(const std::string& i_suggestedName, FileNamed i_done) {
  struct Choice {
    std::shared_ptr<Inbox> inbox;
    FileNamed done;
    std::string suggested;  // kept until the dialog is done with it
  };
  auto choice =
      std::make_unique<Choice>(m_inbox, std::move(i_done), i_suggestedName);
  const char* const suggested = choice->suggested.c_str();
  // SDL's types, `int` among them. It may call this on another thread.
  const auto chosen = [](void* const i_choice, const char* const* i_files,
                         const int /*i_filter*/) {
    const std::unique_ptr<Choice> taken(static_cast<Choice*>(i_choice));
    std::optional<std::filesystem::path> path;
    if (i_files != nullptr && *i_files != nullptr) {
      // SDL gives names as UTF-8, on Windows too.
      path = std::filesystem::path(reinterpret_cast<const char8_t*>(*i_files));
    }
    {
      const std::lock_guard lock(taken->inbox->mutex);
      taken->inbox->tasks.emplace_back(
          [done = std::move(taken->done), path = std::move(path)] {
            done(path);
          });
    }
    wake(taken->inbox->wakeEvent);
  };
  SDL_ShowSaveFileDialog(chosen, choice.release(), m_window, nullptr, 0,
                         suggested);
}

void Window::chooseFolder(FolderChosen i_done) {
  struct Choice {
    std::shared_ptr<Inbox> inbox;
    FolderChosen done;
  };
  auto choice = std::make_unique<Choice>(m_inbox, std::move(i_done));
  // SDL's types, `int` among them. It may call this on another thread.
  const auto chosen = [](void* const i_choice, const char* const* i_folders,
                         const int /*i_filter*/) {
    const std::unique_ptr<Choice> taken(static_cast<Choice*>(i_choice));
    std::optional<std::filesystem::path> path;
    if (i_folders != nullptr && *i_folders != nullptr) {
      // SDL gives names as UTF-8, on Windows too.
      path =
          std::filesystem::path(reinterpret_cast<const char8_t*>(*i_folders));
    }
    {
      const std::lock_guard lock(taken->inbox->mutex);
      taken->inbox->tasks.emplace_back(
          [done = std::move(taken->done), path = std::move(path)] {
            done(path);
          });
    }
    wake(taken->inbox->wakeEvent);
  };
  SDL_ShowOpenFolderDialog(chosen, choice.release(), m_window, nullptr, false);
}

void Window::onDrop(Dropped i_dropped) { m_dropped = std::move(i_dropped); }

std::optional<WindowPlace> Window::dragAt() const { return m_drag->dragAt(); }

std::function<void(std::function<void()>)> Window::poster() const {
  return [inbox = m_inbox](std::function<void()> i_task) {
    {
      const std::lock_guard lock(inbox->mutex);
      inbox->tasks.push_back(std::move(i_task));
    }
    wake(inbox->wakeEvent);
  };
}

void Window::redrawWithin(const uint32_t i_milliseconds) {
  m_redrawWithin = i_milliseconds;
}

void Window::runInbox() {
  std::vector<std::function<void()>> tasks;
  {
    const std::lock_guard lock(m_inbox->mutex);
    tasks = std::exchange(m_inbox->tasks, {});
  }
  for (const std::function<void()>& task : tasks) {
    task();
  }
}

void Window::handle(const SDL_Event& i_event) {
  ImGui_ImplSDL3_ProcessEvent(&i_event);
  m_framesLeft = SETTLE_FRAMES;

  switch (i_event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      m_closed = true;
      break;
    case SDL_EVENT_TEXT_EDITING:
      // Empty once the input method has finished with it. The text belongs to
      // SDL only for now, so it is copied.
      m_composition = i_event.edit.text;
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      m_composition.clear();
      break;
    case SDL_EVENT_DROP_BEGIN:
      m_drag->begin();
      break;
    case SDL_EVENT_DROP_POSITION:
      m_drag->move({i_event.drop.x, i_event.drop.y});
      break;
    case SDL_EVENT_DROP_FILE:
      // SDL gives names as UTF-8, on Windows too.
      m_drag->add(reinterpret_cast<const char8_t*>(i_event.drop.data));
      break;
    case SDL_EVENT_DROP_COMPLETE: {
      // Also when the drag leaves the window: then there is no path.
      WindowDrop drop = m_drag->complete();
      if (!drop.paths.empty() && m_dropped) {
        m_dropped(std::move(drop));
      }
      break;
    }
    // The window went to a display of another scale, or its pixels changed: all
    // that is drawn is drawn again, now and a little later, and the numbers are
    // logged.
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
      m_lateRedraws = RESCALE_REDRAWS;
      logScale("display changed");
      break;
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
      m_lateRedraws = RESCALE_REDRAWS;
      logScale("display scale changed");
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      m_lateRedraws = RESCALE_REDRAWS;
      logScale("pixel size changed");
      break;
    default:
      break;
  }
}

// The log may be left out of a build, as it is in the browser.
void Window::logScale([[maybe_unused]] const char* const i_why) const {
  int width = 0;
  int height = 0;
  int pixelWidth = 0;
  int pixelHeight = 0;
  SDL_GetWindowSize(m_window, &width, &height);
  SDL_GetWindowSizeInPixels(m_window, &pixelWidth, &pixelHeight);
  [[maybe_unused]] const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
  IV_LOG_INFO(
      "window {}: {}x{} units, {}x{} pixels, display scale {:.3f}, pixel "
      "density {:.3f}, Dear ImGui's scale {:.3f}x{:.3f}",
      i_why, width, height, pixelWidth, pixelHeight,
      static_cast<double>(SDL_GetWindowDisplayScale(m_window)),
      static_cast<double>(SDL_GetWindowPixelDensity(m_window)),
      static_cast<double>(scale.x), static_cast<double>(scale.y));
}

void Window::render(const std::function<void()>& i_draw) {
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();
  i_draw();
  drawComposition();
  ImGui::Render();

  // Dear ImGui works in window units, and a Retina display has more pixels.
  const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
  SDL_SetRenderScale(m_renderer, scale.x, scale.y);
  const ImVec4& background = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
  SDL_SetRenderDrawColorFloat(m_renderer, background.x, background.y,
                              background.z, 1.0F);
  SDL_RenderClear(m_renderer);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
}

void Window::drawComposition() {
  // Filled in by the text field that has the cursor, during this frame.
  const ImGuiPlatformImeData& field =
      ImGui::GetCurrentContext()->PlatformImeData;
  if (!field.WantVisible) {
    // The field was left, and what was being composed went with it.
    m_composition.clear();
    return;
  }
  if (m_composition.empty()) {
    return;
  }
  // Drawn over the field at the cursor, underlined, with the style's colors so
  // that it follows the theme. Dear ImGui reports the cursor 1 pixel left.
  const ImVec2 topLeft(field.InputPos.x + 1.0F, field.InputPos.y);
  const float width = ImGui::CalcTextSize(m_composition.c_str()).x;
  const ImVec2 bottomRight(topLeft.x + width,
                           topLeft.y + field.InputLineHeight);
  const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
  ImDrawList& drawList = *ImGui::GetForegroundDrawList();
  drawList.AddRectFilled(topLeft, bottomRight,
                         ImGui::GetColorU32(ImGuiCol_PopupBg));
  drawList.AddText(topLeft, textColor, m_composition.c_str());
  drawList.AddLine(ImVec2(topLeft.x, bottomRight.y), bottomRight, textColor);
}

}  // namespace iv::ui
