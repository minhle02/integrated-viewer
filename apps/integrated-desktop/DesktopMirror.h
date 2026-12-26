#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>

#include "DesktopScreen.h"
#include "PanelOverlay.h"
#include "iv/base/Log.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/OpenH264Sink.h"
#include "iv/platform/PictureSlot.h"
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
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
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

// One mirror of the integrated desktop app, with all its parts. The members are
// in the order that they are made, and go in the reverse of it.
class DesktopMirror {
 public:
  // The hub, the devices, the window and the plugins' host must outlive this
  // object. It gives its scrcpyChannel to the host while it lives. A decoder
  // that cannot be loaded gives no sink: a start then fails with the reason.
  // The decoder runs on the loop's CPU pool: make this object before the
  // loop starts, and end it after the loop stops.
  DesktopMirror(scrcpy::MirrorHub& o_hub, ports::DeviceService& o_devices,
                ui::Window& o_window, const std::filesystem::path& i_decoder,
                scrcpy::MirrorState i_start, MirrorPanel i_panel)
      : m_sink(loadSink(i_decoder, m_slot, o_window)),
        m_service(o_hub, m_sink.get(), o_window.waker()),
        m_effects(m_service, o_devices),
        m_source(m_service, o_devices, o_window.waker()),
        m_runtime(scrcpy::PanelOverlay::startState(
                      i_panel.settings, i_panel.section, std::move(i_start)),
                  m_effects, {m_source}, o_window.waker()),
        m_channel(m_runtime.dispatcher(),
                  [this]() -> const scrcpy::MirrorState& {
                    return m_runtime.state();
                  }),
        m_screen(m_slot, o_window),
        m_overlay(makeOverlay(i_panel, o_window)),
        m_view(m_screen, &m_overlay),
        m_host(*i_panel.host),
        m_place(i_panel.slot) {
    m_host.setScrcpyChannel(m_place, &m_channel);
  }

  ~DesktopMirror() { m_host.setScrcpyChannel(m_place, nullptr); }

  DesktopMirror(const DesktopMirror&) = delete;
  DesktopMirror& operator=(const DesktopMirror&) = delete;
  DesktopMirror(DesktopMirror&&) = delete;
  DesktopMirror& operator=(DesktopMirror&&) = delete;

  mvu::Runtime<scrcpy::MirrorUpdate>& runtime() { return m_runtime; }
  scrcpy::ScrcpyWidgetView& view() { return m_view; }

 private:
  static std::unique_ptr<platform::OpenH264Sink> loadSink(
      const std::filesystem::path& i_decoder, platform::PictureSlot& o_slot,
      ui::Window& o_window) {
    auto sink =
        platform::OpenH264Sink::load(i_decoder, o_slot, o_window.waker());
    if (!sink) {
      IV_LOG_ERROR("no video decoder: {}", sink.error().message);
      return nullptr;
    }
    return std::move(*sink);
  }

  static scrcpy::PanelOverlay makeOverlay(const MirrorPanel& i_panel,
                                          ui::Window& o_window) {
    return scrcpy::PanelOverlay(*i_panel.host, i_panel.slot, i_panel.settings,
                                i_panel.section,
                                [&o_window](const uint32_t i_milliseconds) {
                                  o_window.redrawWithin(i_milliseconds);
                                });
  }

  platform::PictureSlot m_slot;
  std::unique_ptr<platform::OpenH264Sink> m_sink;
  scrcpy::MirrorService m_service;
  scrcpy::MirrorEffects m_effects;
  scrcpy::MirrorSource m_source;
  mvu::Runtime<scrcpy::MirrorUpdate> m_runtime;
  scrcpy::MirrorScrcpyChannel m_channel;
  scrcpy::DesktopScreen m_screen;
  scrcpy::PanelOverlay m_overlay;
  scrcpy::ScrcpyWidgetView m_view;
  plugin::PluginHost& m_host;
  plugin::MirrorSlot m_place;
};

}  // namespace iv::integrated
