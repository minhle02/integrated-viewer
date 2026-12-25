#include "iv/platform/BrowserVideo.h"

#include <emscripten/em_macros.h>
#include <emscripten/threading.h>

#include <cstdint>
#include <memory>
#include <utility>

// In BrowserVideo.js.
extern "C" {

int32_t ivWebVideoOffered();
void ivWebVideoAdd(const void* i_owner);  // from any thread
// These three run on the main thread only.
void ivWebVideoPush(const void* i_owner, const void* i_bytes, uint32_t i_length,
                    double i_pts, int32_t i_isKeyFrame, const char* i_codec);
void ivWebVideoReset(const void* i_owner);
void ivWebVideoForget(const void* i_owner);
// From any thread.
void ivWebVideoPlace(const void* i_owner, double i_x, double i_y,
                     double i_width, double i_height, double i_displayWidth,
                     double i_displayHeight, const void* i_holes,
                     int32_t i_count);
void ivWebVideoHide(const void* i_owner);

// Called by BrowserVideo.js, on the main thread.
EMSCRIPTEN_KEEPALIVE void ivBrowserVideoFailed(void* const o_owner,
                                               const char* const i_message) {
  static_cast<iv::platform::BrowserVideo*>(o_owner)->fail(i_message);
}

}  // extern "C"

namespace iv::platform {

BrowserVideo::BrowserVideo() { ivWebVideoAdd(this); }

BrowserVideo::~BrowserVideo() {
  // After the work that is waiting, which holds this pointer. The main thread
  // cannot wait for itself: it runs that work now.
  if (emscripten_is_main_runtime_thread() != 0) {
    m_queue.execute();
    ivWebVideoForget(this);
    return;
  }
  static_cast<void>(m_queue.proxySync(emscripten_main_runtime_thread_id(),
                                      [this] { ivWebVideoForget(this); }));
}

bool BrowserVideo::isOffered() { return ivWebVideoOffered() != 0; }

std::expected<void, base::Error> BrowserVideo::push(
    ports::VideoPacket i_packet) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_error) {
      auto error = std::move(*m_error);
      m_error.reset();
      return std::unexpected(std::move(error));
    }
  }
  // The device loop of the web runs on the main thread: the packet goes at
  // once.
  if (emscripten_is_main_runtime_thread() != 0) {
    ivWebVideoPush(this, i_packet.bytes.data(),
                   static_cast<uint32_t>(i_packet.bytes.size()),
                   static_cast<double>(i_packet.pts),
                   i_packet.isKeyFrame ? 1 : 0, i_packet.codec.c_str());
    return {};
  }
  // A std::function must be copyable. The packet is freed when the main thread
  // has run the call, and so has copied the bytes.
  const auto packet =
      std::make_shared<const ports::VideoPacket>(std::move(i_packet));
  const bool given =
      m_queue.proxyAsync(emscripten_main_runtime_thread_id(), [this, packet] {
        ivWebVideoPush(this, packet->bytes.data(),
                       static_cast<uint32_t>(packet->bytes.size()),
                       static_cast<double>(packet->pts),
                       packet->isKeyFrame ? 1 : 0, packet->codec.c_str());
      });
  if (!given) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO, "the browser did not take the video"});
  }
  return {};
}

void BrowserVideo::reset() {
  // The error of the old video goes with it, after the decoder does.
  const auto clear = [this] {
    ivWebVideoReset(this);
    const std::scoped_lock lock(m_mutex);
    m_error.reset();
  };
  if (emscripten_is_main_runtime_thread() != 0) {
    clear();
    return;
  }
  m_queue.proxyAsync(emscripten_main_runtime_thread_id(), clear);
}

void BrowserVideo::place(const float i_x, const float i_y, const float i_width,
                         const float i_height, const float i_displayWidth,
                         const float i_displayHeight,
                         const std::span<const VideoHole> i_holes) {
  // The call waits for the main thread, so the holes outlive it.
  ivWebVideoPlace(this, i_x, i_y, i_width, i_height, i_displayWidth,
                  i_displayHeight, i_holes.data(),
                  static_cast<int32_t>(i_holes.size()));
}

void BrowserVideo::hide() { ivWebVideoHide(this); }

void BrowserVideo::fail(const std::string& i_message) {
  const std::scoped_lock lock(m_mutex);
  if (!m_error) {
    m_error = base::Error{base::ERROR_CODE_IO, i_message};
  }
}

}  // namespace iv::platform
