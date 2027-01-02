#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/platform/BrowserVideo.h"
#include "iv/scrcpy/api/Mirror.h"

namespace iv::scrcpy {

// What the site says of its shared mirror.
struct SharedMirrorOffer {
  std::string title;       // the choice on the settings page
  bool isDefault = false;  // used until the user picks a source
};

// How long the host has for an answer.
struct SharedMirrorTimes {
  std::chrono::milliseconds start{15000};
  std::chrono::milliseconds list{10000};
};

// The mirror that a backend shares with many viewers, through the page's
// window.ivMirrorHost (apps/web-common/server/src/IvMirrorHost.ts). Nothing is
// started on the device. The pictures come as a media track, which the browser
// shows by itself, or as packets, which BrowserVideo decodes. Web only, main
// thread only.
class BrowserSharedMirror final : public Mirror {
 public:
  // Nothing if the page has no window.ivMirrorHost.
  static std::optional<SharedMirrorOffer> offer();

  // o_video shows the pictures, and must outlive this object. i_wake is called
  // when events are waiting. It must not throw.
  BrowserSharedMirror(platform::BrowserVideo& o_video,
                      std::function<void()> i_wake,
                      const SharedMirrorTimes& i_times = {});
  BrowserSharedMirror(const BrowserSharedMirror&) = delete;
  BrowserSharedMirror& operator=(const BrowserSharedMirror&) = delete;
  BrowserSharedMirror(BrowserSharedMirror&&) = delete;
  BrowserSharedMirror& operator=(BrowserSharedMirror&&) = delete;
  ~BrowserSharedMirror() override;

  void start(const MirrorRequest& i_request) override;
  void stop() override;
  void send(ControlMessage i_message) override;
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override;
  std::vector<MirrorEvent> drain() override;

  // Called by BrowserSharedMirror.js. It calls them for the last start and the
  // last list only.
  void takeStarted(std::string i_deviceName, uint32_t i_width,
                   uint32_t i_height);
  void takeSized(uint32_t i_width, uint32_t i_height);
  void takePacket(std::span<const std::byte> i_bytes, uint64_t i_pts,
                  bool i_isKeyFrame);
  void takeStopped(std::string i_reason);
  void takeDisplay(Display i_display);
  // The list is whole, or failed with a reason.
  void takeListed(std::optional<std::string> i_reason);

 private:
  void tell(MirrorEvent i_event);

  platform::BrowserVideo& m_video;
  std::function<void()> m_wake;
  SharedMirrorTimes m_times;
  uint64_t m_ticket = 0U;      // of the last start
  uint64_t m_listTicket = 0U;  // of the last list
  uint32_t m_width = 0U;
  uint32_t m_height = 0U;
  std::string m_codec;              // of the last key packet that had an SPS
  std::vector<Display> m_displays;  // of the list that comes in
  std::vector<MirrorEvent> m_events;
};

}  // namespace iv::scrcpy
