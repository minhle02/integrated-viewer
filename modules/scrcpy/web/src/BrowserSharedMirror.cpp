#include "iv/scrcpy/web/BrowserSharedMirror.h"

#include <emscripten/em_macros.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/scrcpy/core/SpsReader.h"

// In BrowserSharedMirror.js. i_owner is the BrowserSharedMirror, and names it
// there.
extern "C" {

int32_t ivWebSharedOffer();
char* ivWebSharedTitle();  // made with malloc, or null
void ivWebSharedStart(const void* i_owner, const void* i_video,
                      const char* i_serial, uint32_t i_displayId,
                      double i_limit);
void ivWebSharedStop(const void* i_owner);
void ivWebSharedForget(const void* i_owner);
void ivWebSharedTouch(const void* i_owner, int32_t i_action, double i_pointerId,
                      uint32_t i_x, uint32_t i_y, uint32_t i_videoWidth,
                      uint32_t i_videoHeight);
void ivWebSharedScroll(const void* i_owner, uint32_t i_x, uint32_t i_y,
                       uint32_t i_videoWidth, uint32_t i_videoHeight,
                       double i_dx, double i_dy, uint32_t i_buttons);
void ivWebSharedKey(const void* i_owner, int32_t i_action, uint32_t i_keycode,
                    uint32_t i_repeat, uint32_t i_meta);
void ivWebSharedText(const void* i_owner, const char* i_text);
void ivWebSharedBack(const void* i_owner, int32_t i_action);
void ivWebSharedList(const void* i_owner, const char* i_serial, double i_limit);

// Called by BrowserSharedMirror.js.
EMSCRIPTEN_KEEPALIVE void ivWebSharedStarted(void* const o_owner,
                                             const char* const i_deviceName,
                                             const uint32_t i_width,
                                             const uint32_t i_height) {
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takeStarted(
      i_deviceName, i_width, i_height);
}

EMSCRIPTEN_KEEPALIVE void ivWebSharedSized(void* const o_owner,
                                           const uint32_t i_width,
                                           const uint32_t i_height) {
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takeSized(i_width,
                                                                    i_height);
}

EMSCRIPTEN_KEEPALIVE void ivWebSharedPacket(void* const o_owner,
                                            const std::byte* const i_bytes,
                                            const uint32_t i_length,
                                            const double i_pts,
                                            const int32_t i_isKeyFrame) {
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takePacket(
      {i_bytes, i_length}, static_cast<uint64_t>(std::max(i_pts, 0.0)),
      i_isKeyFrame != 0);
}

EMSCRIPTEN_KEEPALIVE void ivWebSharedStopped(void* const o_owner,
                                             const char* const i_reason) {
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takeStopped(i_reason);
}

EMSCRIPTEN_KEEPALIVE void ivWebSharedDisplay(void* const o_owner,
                                             const uint32_t i_id,
                                             const uint32_t i_width,
                                             const uint32_t i_height,
                                             const char* const i_device) {
  const std::string device(i_device);
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takeDisplay(
      {.id = i_id,
       .width = i_width,
       .height = i_height,
       .device = device.empty() ? std::nullopt : std::optional(device)});
}

EMSCRIPTEN_KEEPALIVE void ivWebSharedListed(void* const o_owner,
                                            const char* const i_reason) {
  static_cast<iv::scrcpy::BrowserSharedMirror*>(o_owner)->takeListed(
      i_reason == nullptr ? std::nullopt
                          : std::optional<std::string>(i_reason));
}

}  // extern "C"

namespace iv::scrcpy {
namespace {

constexpr const char* DEFAULT_TITLE = "Shared mirror";

}  // namespace

std::optional<SharedMirrorOffer> BrowserSharedMirror::offer() {
  const int32_t offered = ivWebSharedOffer();
  if (offered == 0) {
    return std::nullopt;
  }
  const std::unique_ptr<char, decltype(&std::free)> title(ivWebSharedTitle(),
                                                          &std::free);
  return SharedMirrorOffer{
      .title = title == nullptr ? DEFAULT_TITLE : std::string(title.get()),
      .isDefault = offered == 2};
}

BrowserSharedMirror::BrowserSharedMirror(platform::BrowserVideo& o_video,
                                         std::function<void()> i_wake,
                                         const SharedMirrorTimes& i_times)
    : m_video(o_video), m_wake(std::move(i_wake)), m_times(i_times) {}

BrowserSharedMirror::~BrowserSharedMirror() { ivWebSharedForget(this); }

void BrowserSharedMirror::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("joining the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
  ivWebSharedStop(this);
  m_video.reset();
  m_ticket = i_request.ticket;
  m_width = 0U;
  m_height = 0U;
  m_codec.clear();
  tell(PhaseChanged{m_ticket, MIRROR_STEP_JOINING});
  ivWebSharedStart(this, &m_video, i_request.serial.c_str(),
                   i_request.displayId,
                   static_cast<double>(m_times.start.count()));
}

void BrowserSharedMirror::stop() {
  IV_LOG_INFO("leaving the shared mirror");
  ivWebSharedStop(this);
  m_video.reset();
}

void BrowserSharedMirror::send(ControlMessage i_message) {
  std::visit(
      [this](const auto& i_one) {
        using Kind = std::decay_t<decltype(i_one)>;
        if constexpr (std::is_same_v<Kind, Touch>) {
          // Signed, so that the finger of the mouse is -2.
          ivWebSharedTouch(
              this, i_one.action,
              static_cast<double>(static_cast<int64_t>(i_one.pointerId)),
              i_one.x, i_one.y, i_one.videoWidth, i_one.videoHeight);
        } else if constexpr (std::is_same_v<Kind, Scroll>) {
          ivWebSharedScroll(this, i_one.x, i_one.y, i_one.videoWidth,
                            i_one.videoHeight, i_one.dx, i_one.dy,
                            i_one.buttons);
        } else if constexpr (std::is_same_v<Kind, InjectKeycode>) {
          ivWebSharedKey(this, i_one.action, i_one.keycode, i_one.repeat,
                         i_one.meta);
        } else if constexpr (std::is_same_v<Kind, InjectText>) {
          ivWebSharedText(this, i_one.utf8.c_str());
        } else {
          static_assert(std::is_same_v<Kind, BackOrScreenOn>);
          ivWebSharedBack(this, i_one.action);
        }
      },
      i_message);
}

void BrowserSharedMirror::listDisplays(const std::string& i_serial,
                                       const uint64_t i_ticket) {
  m_listTicket = i_ticket;
  m_displays.clear();
  ivWebSharedList(this, i_serial.c_str(),
                  static_cast<double>(m_times.list.count()));
}

std::vector<MirrorEvent> BrowserSharedMirror::drain() {
  return std::exchange(m_events, {});
}

void BrowserSharedMirror::takeStarted(std::string i_deviceName,
                                      const uint32_t i_width,
                                      const uint32_t i_height) {
  m_width = i_width;
  m_height = i_height;
  tell(Started{m_ticket, std::move(i_deviceName), i_width, i_height});
}

void BrowserSharedMirror::takeSized(const uint32_t i_width,
                                    const uint32_t i_height) {
  m_width = i_width;
  m_height = i_height;
  tell(VideoSized{m_ticket, i_width, i_height});
}

void BrowserSharedMirror::takePacket(const std::span<const std::byte> i_bytes,
                                     const uint64_t i_pts,
                                     const bool i_isKeyFrame) {
  const auto fail = [this](std::string i_reason) {
    ivWebSharedStop(this);
    takeStopped(std::move(i_reason));
  };
  if (!platform::BrowserVideo::isOffered()) {
    fail("the video decoder is missing");
    return;
  }
  if (i_isKeyFrame) {
    if (auto sps = SpsReader::read(i_bytes)) {
      m_codec = std::move(sps->codec);
    } else if (m_codec.empty()) {
      fail("The first key frame of the shared mirror has no SPS.");
      return;
    }
  }
  const auto pushed = m_video.push({.bytes = {i_bytes.begin(), i_bytes.end()},
                                    .pts = i_pts,
                                    .isKeyFrame = i_isKeyFrame,
                                    .codec = m_codec,
                                    .width = m_width,
                                    .height = m_height});
  if (!pushed) {
    fail(pushed.error().message);
  }
}

void BrowserSharedMirror::takeStopped(std::string i_reason) {
  IV_LOG_WARNING("the shared mirror ended: {}", i_reason);
  m_video.reset();
  tell(
      Stopped{m_ticket, base::Error{base::ERROR_CODE_IO, std::move(i_reason)}});
}

void BrowserSharedMirror::takeDisplay(Display i_display) {
  m_displays.push_back(std::move(i_display));
}

void BrowserSharedMirror::takeListed(std::optional<std::string> i_reason) {
  DisplaysListed listed{m_listTicket, std::exchange(m_displays, {}), {}};
  if (i_reason) {
    IV_LOG_WARNING("the displays are not known: {}", *i_reason);
    listed.error = base::Error{base::ERROR_CODE_IO, std::move(*i_reason)};
  }
  // The app takes the first one by default.
  std::ranges::stable_partition(listed.displays, &Display::isBuiltIn);
  tell(std::move(listed));
}

void BrowserSharedMirror::tell(MirrorEvent i_event) {
  m_events.push_back(std::move(i_event));
  m_wake();
}

}  // namespace iv::scrcpy
