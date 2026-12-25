#include "PanelOverlay.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "iv/plugin/host/PanelSettings.h"

namespace iv::scrcpy {
namespace {

// A drag of a selection shorter than this, in UI units, is a click.
constexpr float SHORTEST_DRAG = 4.0F;

plugin::PointerKind kindOf(const OverlayInput i_input) {
  switch (i_input) {
    case OVERLAY_INPUT_PRESS:
      return plugin::POINTER_KIND_PRESS;
    case OVERLAY_INPUT_RELEASE:
      return plugin::POINTER_KIND_RELEASE;
    case OVERLAY_INPUT_WHEEL:
      return plugin::POINTER_KIND_WHEEL;
    case OVERLAY_INPUT_HOVER:
      return plugin::POINTER_KIND_HOVER;
    case OVERLAY_INPUT_MOVE:
    case OVERLAY_INPUT_MAX:
      break;
  }
  return plugin::POINTER_KIND_MOVE;
}

}  // namespace

PanelOverlay::PanelOverlay(std::vector<std::filesystem::path> i_folders,
                           mvu::Dispatch<MirrorMsg> i_dispatch,
                           ExecInbox& o_inbox,
                           kvstorage::Store* const o_settings,
                           const std::string_view i_section,
                           std::function<void(uint32_t)> i_redrawWithin,
                           std::unique_ptr<plugin::OverlayPainter> i_painter,
                           std::unique_ptr<plugin::AssetSource> i_assets)
    : m_host(std::move(i_folders), {}, std::move(i_assets)),
      m_device(std::move(i_dispatch), o_inbox),
      m_panel(m_host, m_device,
              plugin::PanelSettings::read(o_settings, i_section),
              [o_settings, section = std::string(i_section)](
                  const plugin::PanelChoice& i_choice) {
                if (o_settings != nullptr) {
                  plugin::PanelSettings::write(*o_settings, i_choice, section);
                }
              }),
      m_redrawWithin(std::move(i_redrawWithin)),
      m_painter(i_painter ? std::move(i_painter)
                          : std::make_unique<plugin::ImGuiOverlayPainter>()),
      m_settings(o_settings),
      m_section(i_section) {}

MirrorState PanelOverlay::startState(const kvstorage::Store* const i_settings,
                                     const std::string_view i_section,
                                     MirrorState i_start) {
  i_start.panelOpen = plugin::PanelSettings::readOpen(i_settings, i_section);
  return i_start;
}

void PanelOverlay::draw(const Rect& i_bounds, const OverlayFrame& i_frame,
                        const ui::Look& i_look) {
  m_display = {i_frame.displayWidth, i_frame.displayHeight};
  // The first frame only takes the value that the app started with.
  if (m_open && *m_open != i_frame.panelOpen && m_settings != nullptr) {
    plugin::PanelSettings::writeOpen(*m_settings, i_frame.panelOpen, m_section);
  }
  m_open = i_frame.panelOpen;
  m_host.scene().setShown(i_frame.overlayShown);
  if (m_display.width == 0U || m_display.height == 0U) {
    m_host.scene().setMouse(std::nullopt);
  }
  m_host.tick(m_device, {.ready = i_frame.enabled, .display = m_display});
  if (i_frame.panelOpen) {
    m_panel.draw(
        plugin::Rect{i_bounds.x, i_bounds.y, i_bounds.width, i_bounds.height},
        i_frame.enabled, i_look);
  }
  // A handler that the panel ran may wait too: ask after the panel.
  if (const auto wake = m_host.nextWake(); wake && m_redrawWithin) {
    m_redrawWithin(static_cast<uint32_t>(wake->count()));
  }
}

plugin::PointerEvent PanelOverlay::toDisplay(const ScreenPoint& i_at,
                                             const Rect& i_picture) const {
  const auto width = static_cast<float>(m_display.width);
  const auto height = static_cast<float>(m_display.height);
  plugin::PointerEvent event;
  // Held at the edge of the picture during a gesture.
  event.x =
      std::clamp((i_at.x - i_picture.x) / i_picture.width * width, 0.0F, width);
  event.y = std::clamp((i_at.y - i_picture.y) / i_picture.height * height, 0.0F,
                       height);
  return event;
}

void PanelOverlay::paint(const Rect& i_picture,
                         const std::optional<ScreenPoint>& i_mouse,
                         const ui::Look& i_look) {
  const bool known = m_display.width != 0U && m_display.height != 0U &&
                     i_picture.width > 0.0F && i_picture.height > 0.0F;
  plugin::OverlayScene& scene = m_host.scene();
  if (known && i_mouse) {
    plugin::PointerEvent mouse = toDisplay(*i_mouse, i_picture);
    mouse.kind = plugin::POINTER_KIND_HOVER;
    scene.setMouse(mouse);
  } else {
    scene.setMouse(std::nullopt);
  }
  std::optional<plugin::Point> mouse;
  if (i_mouse) {
    mouse = plugin::Point{i_mouse->x, i_mouse->y};
  }
  m_painter->paint({plugin::Rect{i_picture.x, i_picture.y, i_picture.width,
                                 i_picture.height},
                    m_display, mouse},
                   scene, i_look);
}

bool PanelOverlay::pointer(const OverlayPointer& i_event) {
  if (m_display.width == 0U || m_display.height == 0U ||
      i_event.picture.width <= 0.0F || i_event.picture.height <= 0.0F) {
    return false;
  }
  plugin::PointerEvent event = toDisplay(i_event.at, i_event.picture);
  event.kind = kindOf(i_event.kind);
  event.steps = i_event.steps;
  const float shortest = SHORTEST_DRAG * static_cast<float>(m_display.width) /
                         i_event.picture.width;
  return m_host.pointer(event, shortest, m_device);
}

bool PanelOverlay::escape() {
  plugin::OverlayScene& scene = m_host.scene();
  if (!scene.capture()) {
    return false;
  }
  scene.endCapture(plugin::CAPTURE_END_CANCELLED);
  return true;
}

bool PanelOverlay::hasOverlay() const {
  return std::ranges::any_of(m_host.plugins(), [](const auto& i_plugin) {
    return i_plugin->manifest().api >= 2U && !i_plugin->error();
  });
}

std::optional<std::string> PanelOverlay::statusNote() const {
  const auto& capture = m_host.scene().capture();
  if (!capture || capture->slot >= m_host.plugins().size()) {
    return std::nullopt;
  }
  const std::string& name = m_host.plugins()[capture->slot]->manifest().name;
  switch (capture->kind) {
    case plugin::CAPTURE_KIND_REGION:
      return std::format("Select a region for {}", name);
    case plugin::CAPTURE_KIND_POINT:
      return std::format("Select a point for {}", name);
    case plugin::CAPTURE_KIND_EVENTS:
    case plugin::CAPTURE_KIND_MAX:
      break;
  }
  return std::format("{} has the mouse", name);
}

}  // namespace iv::scrcpy
