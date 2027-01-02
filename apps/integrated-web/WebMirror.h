#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "BrowserOverlayPainter.h"
#include "MirrorSourceChoice.h"
#include "PanelOverlay.h"
#include "WebScreen.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserVideo.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/app/MirrorEffects.h"
#include "iv/scrcpy/app/MirrorScrcpyChannel.h"
#include "iv/scrcpy/app/MirrorSource.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/mirror/MirrorHub.h"
#include "iv/scrcpy/mirror/MirrorService.h"
#include "iv/scrcpy/mirror/MirrorSwitch.h"
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
#include "iv/scrcpy/web/BrowserSharedMirror.h"
#include "iv/ui/Window.h"

namespace iv::integrated {

// The plugin panel of a mirror: the plugins of the window, the mirror's place
// among them, the settings, and the section of the settings where the panel
// keeps its choice (see plugin::PanelSettings).
struct MirrorPanel {
  plugin::PluginHost* host = nullptr;
  plugin::MirrorSlot slot = plugin::MIRROR_SLOT_FIRST;
  kvstorage::Store* settings = nullptr;
  std::string_view section = plugin::PanelSettings::SECTION;
};

// One mirror of the integrated web page, with all its parts. Each has its own
// video and its own canvas. The members are in the order that they are made,
// and go in the reverse of it.
class WebMirror {
 public:
  // The hub, the devices, the window, the choice of the source and the plugins'
  // host must outlive this object. It gives its scrcpyChannel to the host while
  // it lives. In a browser with no decoder, a start of the built-in mirror
  // fails. A shared mirror can still show a media track. i_viewerWindow is the
  // window of Dear ImGui that holds the picture. Make this object before the
  // loop starts, and end it after the loop stops.
  WebMirror(scrcpy::MirrorHub& o_hub, ports::DeviceService& o_devices,
            ui::Window& o_window, scrcpy::MirrorState i_start,
            const char* const i_viewerWindow, MirrorPanel i_panel,
            const apps::MirrorSourceChoice& i_mirrorSource)
      : m_service(o_hub, hasDecoder() ? &m_video : nullptr, o_window.waker()),
        m_mirror(
            m_service, makeShared(m_shared, m_video, o_window),
            [&i_mirrorSource] { return i_mirrorSource.usesShared(); },
            o_window.waker()),
        m_effects(m_mirror, o_devices),
        m_source(m_mirror, o_devices, o_window.waker()),
        m_runtime(scrcpy::PanelOverlay::startState(
                      i_panel.settings, i_panel.section, std::move(i_start)),
                  m_effects, {m_source}, o_window.waker()),
        m_channel(m_runtime.dispatcher(),
                  [this]() -> const scrcpy::MirrorState& {
                    return m_runtime.state();
                  }),
        m_screen(&m_video, i_viewerWindow),
        m_overlay(makeOverlay(i_panel, o_window)),
        m_view(m_screen, &m_overlay),
        m_host(*i_panel.host),
        m_place(i_panel.slot) {
    m_host.setScrcpyChannel(m_place, &m_channel);
  }

  ~WebMirror() { m_host.setScrcpyChannel(m_place, nullptr); }

  WebMirror(const WebMirror&) = delete;
  WebMirror& operator=(const WebMirror&) = delete;
  WebMirror(WebMirror&&) = delete;
  WebMirror& operator=(WebMirror&&) = delete;

  // Whether the browser can decode the video of the built-in mirror.
  static bool hasDecoder() { return platform::BrowserVideo::isOffered(); }
  mvu::Runtime<scrcpy::MirrorUpdate>& runtime() { return m_runtime; }
  scrcpy::ScrcpyWidgetView& view() { return m_view; }
  scrcpy::WebScreen& screen() { return m_screen; }

 private:
  // The shared mirror in its place, or null if the site offers none.
  static scrcpy::Mirror* makeShared(
      std::optional<scrcpy::BrowserSharedMirror>& o_shared,
      platform::BrowserVideo& o_video, ui::Window& o_window) {
    if (!scrcpy::BrowserSharedMirror::offer()) {
      return nullptr;
    }
    return &o_shared.emplace(o_video, o_window.waker());
  }

  scrcpy::PanelOverlay makeOverlay(const MirrorPanel& i_panel,
                                   ui::Window& o_window) {
    return scrcpy::PanelOverlay(
        *i_panel.host, i_panel.slot, i_panel.settings, i_panel.section,
        [&o_window](const uint32_t i_milliseconds) {
          o_window.redrawWithin(i_milliseconds);
        },
        // Dear ImGui draws under the video's canvas.
        std::make_unique<scrcpy::BrowserOverlayPainter>(&m_video));
  }

  platform::BrowserVideo m_video;  // the mirrors feed it
  scrcpy::MirrorService m_service;
  std::optional<scrcpy::BrowserSharedMirror> m_shared;
  scrcpy::MirrorSwitch m_mirror;  // the one of the two that the user wants
  scrcpy::MirrorEffects m_effects;
  scrcpy::MirrorSource m_source;
  mvu::Runtime<scrcpy::MirrorUpdate> m_runtime;
  scrcpy::MirrorScrcpyChannel m_channel;
  scrcpy::WebScreen m_screen;
  scrcpy::PanelOverlay m_overlay;
  scrcpy::ScrcpyWidgetView m_view;
  plugin::PluginHost& m_host;
  plugin::MirrorSlot m_place;
};

}  // namespace iv::integrated
