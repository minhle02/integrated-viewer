#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "BrowserOverlayPainter.h"
#include "FetchAssetSource.h"
#include "PanelOverlay.h"
#include "WebScreen.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserVideo.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorEffects.h"
#include "iv/scrcpy/app/MirrorSource.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/mirror/MirrorHub.h"
#include "iv/scrcpy/mirror/MirrorService.h"
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
#include "iv/ui/Window.h"

namespace iv::integrated {

// The plugin panel of a mirror: the folders of the plugins, the settings, and
// the section of the settings where the panel keeps its choice (see
// plugin::PanelSettings).
struct MirrorPanel {
  std::vector<std::filesystem::path> folders = {};
  kvstorage::Store* settings = nullptr;
  std::string_view section = plugin::PanelSettings::SECTION;
};

// One mirror of the integrated web page, with all its parts, as
// apps/scrcpy-web has them. Each has its own video and its own canvas. The
// members are in the order that they are made, and go in the reverse of it.
class WebMirror {
 public:
  // The hub, the devices and the window must outlive this object. A browser
  // with no decoder gives no video: a start then fails. i_viewerWindow is the
  // window of Dear ImGui that holds the picture. Make this object before the
  // loop starts, and end it after the loop stops.
  WebMirror(scrcpy::MirrorHub& o_hub, ports::DeviceService& o_devices,
            ui::Window& o_window, scrcpy::MirrorState i_start,
            const char* const i_viewerWindow, MirrorPanel i_panel)
      : m_video(platform::BrowserVideo::isOffered()
                    ? std::make_unique<platform::BrowserVideo>()
                    : nullptr),
        m_service(o_hub, m_video.get(), o_window.waker()),
        m_effects(m_service, o_devices, m_inbox),
        m_source(m_service, o_devices, o_window.waker()),
        m_runtime(scrcpy::PanelOverlay::startState(
                      i_panel.settings, i_panel.section, std::move(i_start)),
                  m_effects, {m_source}, o_window.waker()),
        m_screen(m_video.get(), i_viewerWindow),
        m_overlay(makeOverlay(std::move(i_panel), o_window)),
        m_view(m_screen, &m_overlay) {}

  WebMirror(const WebMirror&) = delete;
  WebMirror& operator=(const WebMirror&) = delete;

  bool hasVideo() const { return m_video != nullptr; }
  mvu::Runtime<scrcpy::MirrorUpdate>& runtime() { return m_runtime; }
  scrcpy::ScrcpyWidgetView& view() { return m_view; }
  scrcpy::WebScreen& screen() { return m_screen; }

 private:
  scrcpy::PanelOverlay makeOverlay(MirrorPanel i_panel, ui::Window& o_window) {
    return scrcpy::PanelOverlay(
        std::move(i_panel.folders), m_runtime.dispatcher(), m_inbox,
        i_panel.settings, i_panel.section,
        [&o_window](const uint32_t i_milliseconds) {
          o_window.redrawWithin(i_milliseconds);
        },
        // Dear ImGui draws under the video's canvas.
        std::make_unique<scrcpy::BrowserOverlayPainter>(m_video.get()),
        // A site's plugins have their files on the site.
        std::make_unique<scrcpy::FetchAssetSource>());
  }

  std::unique_ptr<platform::BrowserVideo> m_video;  // the mirror feeds it
  scrcpy::MirrorService m_service;
  scrcpy::ExecInbox m_inbox;
  scrcpy::MirrorEffects m_effects;
  scrcpy::MirrorSource m_source;
  mvu::Runtime<scrcpy::MirrorUpdate> m_runtime;
  scrcpy::WebScreen m_screen;
  scrcpy::PanelOverlay m_overlay;
  scrcpy::ScrcpyWidgetView m_view;
};

}  // namespace iv::integrated
