#include "iv/ui/Window.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui_internal.h>  // for where the text cursor is

#include <limits>
#include <string_view>

namespace iv::ui {
namespace {

// Dear ImGui needs a few frames to settle after something happens.
constexpr uint32_t SETTLE_FRAMES = 3U;
// How often to draw while a text field has the cursor, so that it blinks.
constexpr int32_t BLINK_WAIT_MS = 250;

std::unexpected<base::Error> failure(const std::string_view i_what) {
  return std::unexpected(base::Error{
      base::ERROR_CODE_UNKNOWN, std::string(i_what) + ": " + SDL_GetError()});
}

// SDL and Dear ImGui take file names as UTF-8, on Windows too.
std::string utf8(const std::filesystem::path& i_path) {
  const std::u8string name = i_path.u8string();
  return {name.begin(), name.end()};
}

std::expected<void, base::Error> loadFonts(
    const std::span<const std::byte> i_extraFont) {
  if (i_extraFont.empty()) {
    return {};  // Dear ImGui adds its default font by itself
  }
  ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
  fonts.AddFontDefault();
  ImFontConfig config;
  config.MergeMode = true;
  config.Flags = ImFontFlags_NoLoadError;
  // Read where they are, not copied, and not freed by Dear ImGui.
  config.FontDataOwnedByAtlas = false;
  // Dear ImGui asks for a writable pointer but only reads. Its size is an int.
  const bool added =
      i_extraFont.size() <=
          static_cast<size_t>(std::numeric_limits<int32_t>::max()) &&
      fonts.AddFontFromMemoryTTF(const_cast<std::byte*>(i_extraFont.data()),
                                 static_cast<int32_t>(i_extraFont.size()), 0.0F,
                                 &config) != nullptr;
  if (!added) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "cannot load the extra font"});
  }
  return {};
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
  const auto fonts = loadFonts(i_settings.extraFont);
  if (!fonts) {
    return fonts;
  }

  m_inputStarted = ImGui_ImplSDL3_InitForSDLRenderer(m_window, m_renderer);
  m_rendererStarted = ImGui_ImplSDLRenderer3_Init(m_renderer);
  if (!m_inputStarted || !m_rendererStarted) {
    return failure("cannot start Dear ImGui");
  }
  m_wakeEvent = SDL_RegisterEvents(1);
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
  waitForWork();
  if (m_closed) {
    return false;
  }
  render(i_draw);
  SDL_RenderPresent(m_renderer);
  return true;
}

std::expected<void, base::Error> Window::saveFrame(
    const std::function<void()>& i_draw, const std::filesystem::path& i_path) {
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

std::function<void()> Window::waker() const {
  return [type = m_wakeEvent] {
    SDL_Event event{};
    event.type = type;
    // Safe from any thread. It fails only if the window is gone, and then
    // there is nobody to wake.
    SDL_PushEvent(&event);
  };
}

void Window::waitForWork() {
  SDL_Event event;
  if (m_framesLeft == 0U) {
    // -1 waits for as long as it takes.
    const int32_t timeout = ImGui::GetIO().WantTextInput ? BLINK_WAIT_MS : -1;
    if (SDL_WaitEventTimeout(&event, timeout)) {
      handle(event);
    }
  }
  while (SDL_PollEvent(&event)) {
    handle(event);
  }
  if (m_framesLeft > 0U) {
    --m_framesLeft;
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
    default:
      break;
  }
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
