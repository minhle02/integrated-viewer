#include "iv/platform/OpenH264Sink.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "OpenH264Library.h"
#include "iv/base/Log.h"

namespace iv::platform {
namespace {

// A decoder that refuses this many packets in a row cannot read the video.
constexpr uint32_t MOST_FAILURES = 30U;

// Copies a plane that has i_stride bytes in a row into one that has none to
// spare.
void copyPlane(const uint8_t* const i_source, const int32_t i_stride,
               const uint32_t i_width, const uint32_t i_height,
               std::vector<uint8_t>& o_plane) {
  o_plane.resize(static_cast<size_t>(i_width) * i_height);
  for (uint32_t row = 0U; row < i_height; ++row) {
    std::memcpy(o_plane.data() + static_cast<size_t>(row) * i_width,
                i_source + static_cast<ptrdiff_t>(row) * i_stride, i_width);
  }
}

}  // namespace

std::expected<std::unique_ptr<OpenH264Sink>, base::Error> OpenH264Sink::load(
    const std::filesystem::path& i_library, PictureSlot& o_slot,
    std::function<void()> i_wake) {
  auto library = OpenH264Library::load(i_library);
  if (!library) {
    return std::unexpected(std::move(library.error()));
  }
  return std::unique_ptr<OpenH264Sink>(
      new OpenH264Sink(std::move(*library), o_slot, std::move(i_wake)));
}

OpenH264Sink::OpenH264Sink(std::unique_ptr<OpenH264Library> i_library,
                           PictureSlot& o_slot, std::function<void()> i_wake)
    : m_library(std::move(i_library)),
      m_slot(o_slot),
      m_wake(std::move(i_wake)) {}

OpenH264Sink::~OpenH264Sink() { reset(); }

std::expected<void, base::Error> OpenH264Sink::open() {
  m_decoder = m_library->create();
  if (m_decoder == nullptr) {
    return std::unexpected(base::Error{base::ERROR_CODE_UNKNOWN,
                                       "OpenH264 cannot make a decoder"});
  }
  SDecodingParam parameters{};
  parameters.sVideoProperty.eVideoBsType = VIDEO_BITSTREAM_AVC;
  parameters.eEcActiveIdc = ERROR_CON_DISABLE;
  if (m_decoder->Initialize(&parameters) != 0) {
    m_library->destroy(m_decoder);
    m_decoder = nullptr;
    return std::unexpected(base::Error{base::ERROR_CODE_UNKNOWN,
                                       "OpenH264 cannot start its decoder"});
  }
  return {};
}

void OpenH264Sink::reset() {
  if (m_decoder != nullptr) {
    m_decoder->Uninitialize();
    m_library->destroy(m_decoder);
    m_decoder = nullptr;
  }
  m_failures = 0U;
}

std::expected<void, base::Error> OpenH264Sink::push(
    ports::VideoPacket i_packet) {
  if (m_decoder == nullptr) {
    if (auto opened = open(); !opened) {
      return opened;
    }
  }
  std::array<uint8_t*, 3U> planes{};
  SBufferInfo info{};
  const DECODING_STATE state = m_decoder->DecodeFrameNoDelay(
      reinterpret_cast<const uint8_t*>(i_packet.bytes.data()),
      static_cast<int32_t>(i_packet.bytes.size()), planes.data(), &info);
  if (state != dsErrorFree) {
    IV_LOG_WARNING("OpenH264 refused a packet of {} bytes: state {:#x}",
                   i_packet.bytes.size(), static_cast<uint32_t>(state));
    if (++m_failures >= MOST_FAILURES) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO,
                                         "the decoder cannot read the video"});
    }
  } else {
    m_failures = 0U;
  }
  if (info.iBufferStatus != 1) {
    return {};  // no picture yet
  }

  const SSysMEMBuffer& picture = info.UsrData.sSystemBuffer;
  const auto width = static_cast<uint32_t>(picture.iWidth);
  const auto height = static_cast<uint32_t>(picture.iHeight);
  const uint32_t chromaWidth = (width + 1U) / 2U;
  const uint32_t chromaHeight = (height + 1U) / 2U;
  m_picture.width = width;
  m_picture.height = height;
  copyPlane(planes[0], picture.iStride[0], width, height, m_picture.y);
  copyPlane(planes[1], picture.iStride[1], chromaWidth, chromaHeight,
            m_picture.u);
  copyPlane(planes[2], picture.iStride[1], chromaWidth, chromaHeight,
            m_picture.v);
  m_slot.put(m_picture);
  m_wake();
  return {};
}

}  // namespace iv::platform
