#pragma once

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>

#include "iv/base/Error.h"
#include "iv/platform/Picture.h"
#include "iv/platform/PictureSlot.h"
#include "iv/ports/VideoSink.h"

// OpenH264's decoder, which the library gives.
class ISVCDecoder;

namespace iv::platform {

class OpenH264Library;

// Decodes the packets of an H.264 video with OpenH264, which it loads at run
// time from the binary that Cisco builds, and puts the newest picture in a
// slot. The decoder runs on the thread that pushes, and it takes each packet:
// a decoder needs every packet to decode the next. A picture that the slot's
// reader did not take is dropped for a newer one.
class OpenH264Sink final : public ports::VideoSink {
 public:
  // Fails if the library is not there, or is not OpenH264. i_slot must outlive
  // the sink. i_wake is called after each picture is put in the slot, on the
  // thread that pushes. It must not throw.
  static std::expected<std::unique_ptr<OpenH264Sink>, base::Error> load(
      const std::filesystem::path& i_library, PictureSlot& o_slot,
      std::function<void()> i_wake);

  ~OpenH264Sink() override;

  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override;

  // Lets the decoder go, so that the next video starts with a new one.
  void reset() override;

 private:
  OpenH264Sink(std::unique_ptr<OpenH264Library> i_library, PictureSlot& o_slot,
               std::function<void()> i_wake);

  std::expected<void, base::Error> open();

  std::unique_ptr<OpenH264Library> m_library;
  PictureSlot& m_slot;
  std::function<void()> m_wake;
  ISVCDecoder* m_decoder = nullptr;
  Picture
      m_picture;  // written over for each picture, then swapped into the slot
  uint32_t m_failures = 0U;  // packets in a row that the decoder refused
};

}  // namespace iv::platform
