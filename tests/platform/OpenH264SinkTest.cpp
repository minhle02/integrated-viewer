// The sink decodes with the library that Cisco builds. The same library has an
// encoder, which makes the video here: a picture of a known size and colors.

#include <dlfcn.h>
#include <wels/codec_api.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

#include "iv/platform/OpenH264Sink.h"

namespace iv::platform {
namespace {

constexpr uint32_t WIDTH = 800U;
constexpr uint32_t HEIGHT = 1336U;

// The packets of i_clip.count pictures of a flat color, as the encoder writes
// them: Annex B, the first with the SPS and PPS in front of its key frame.
struct Clip {
  uint32_t width = 0U;
  uint32_t height = 0U;
  uint8_t luma = 0U;
  uint32_t count = 0U;
};

std::vector<std::vector<std::byte>> encode(const Clip& i_clip) {
  void* const library = dlopen(IV_OPENH264_LIBRARY, RTLD_NOW | RTLD_LOCAL);
  REQUIRE(library != nullptr);
  using Create = int (*)(ISVCEncoder**);
  using Destroy = void (*)(ISVCEncoder*);
  const auto create =
      reinterpret_cast<Create>(dlsym(library, "WelsCreateSVCEncoder"));
  const auto destroy =
      reinterpret_cast<Destroy>(dlsym(library, "WelsDestroySVCEncoder"));
  REQUIRE(create != nullptr);
  REQUIRE(destroy != nullptr);

  ISVCEncoder* encoder = nullptr;
  REQUIRE(create(&encoder) == 0);
  SEncParamBase parameters{};
  parameters.iUsageType = CAMERA_VIDEO_REAL_TIME;
  parameters.iPicWidth = static_cast<int>(i_clip.width);
  parameters.iPicHeight = static_cast<int>(i_clip.height);
  parameters.iTargetBitrate = 2000000;
  parameters.fMaxFrameRate = 30.0F;
  REQUIRE(encoder->Initialize(&parameters) == 0);

  const size_t lumaSize = static_cast<size_t>(i_clip.width) * i_clip.height;
  std::vector<uint8_t> luma(lumaSize, i_clip.luma);
  std::vector<uint8_t> chroma(lumaSize / 4U, 128U);
  std::vector<std::vector<std::byte>> packets;
  for (uint32_t index = 0U; index < i_clip.count; ++index) {
    SSourcePicture source{};
    source.iColorFormat = videoFormatI420;
    source.iPicWidth = static_cast<int>(i_clip.width);
    source.iPicHeight = static_cast<int>(i_clip.height);
    source.iStride[0] = static_cast<int>(i_clip.width);
    source.iStride[1] = static_cast<int>(i_clip.width / 2U);
    source.iStride[2] = static_cast<int>(i_clip.width / 2U);
    source.pData[0] = luma.data();
    source.pData[1] = chroma.data();
    source.pData[2] = chroma.data();
    source.uiTimeStamp = static_cast<long long>(index) * 33;
    SFrameBSInfo output{};
    REQUIRE(encoder->EncodeFrame(&source, &output) == cmResultSuccess);
    std::vector<std::byte> bytes;
    for (int layer = 0; layer < output.iLayerNum; ++layer) {
      const SLayerBSInfo& info = output.sLayerInfo[layer];
      size_t size = 0U;
      for (int nal = 0; nal < info.iNalCount; ++nal) {
        size += static_cast<size_t>(info.pNalLengthInByte[nal]);
      }
      const auto* const begin = reinterpret_cast<const std::byte*>(info.pBsBuf);
      bytes.insert(bytes.end(), begin, begin + size);
    }
    if (!bytes.empty()) {
      packets.push_back(std::move(bytes));
    }
  }
  encoder->Uninitialize();
  destroy(encoder);
  dlclose(library);
  return packets;
}

ports::VideoPacket packetOf(std::vector<std::byte> i_bytes, const bool i_key) {
  ports::VideoPacket packet;
  packet.bytes = std::move(i_bytes);
  packet.isKeyFrame = i_key;
  return packet;
}

}  // namespace

TEST_CASE("OpenH264Sink: fails to load a library that is not there") {
  PictureSlot slot;
  const auto sink =
      OpenH264Sink::load("/no/such/libopenh264.dylib", slot, [] {});
  REQUIRE_FALSE(sink.has_value());
  CHECK(sink.error().message.starts_with("cannot load OpenH264"));
}

TEST_CASE("OpenH264Sink: decodes a video to pictures of its size") {
  const auto packets = encode({WIDTH, HEIGHT, 90U, 3U});
  REQUIRE(packets.size() == 3U);

  PictureSlot slot;
  uint32_t wakes = 0U;
  const auto sink =
      OpenH264Sink::load(IV_OPENH264_LIBRARY, slot, [&wakes] { ++wakes; });
  REQUIRE(sink.has_value());
  for (size_t index = 0U; index < packets.size(); ++index) {
    CHECK((*sink)->push(packetOf(packets[index], index == 0U)).has_value());
  }
  CHECK(wakes == 3U);

  Picture picture;
  REQUIRE(slot.take(picture));
  CHECK(picture.width == WIDTH);
  CHECK(picture.height == HEIGHT);
  REQUIRE(picture.y.size() == static_cast<size_t>(WIDTH) * HEIGHT);
  REQUIRE(picture.u.size() == static_cast<size_t>(WIDTH / 2U) * (HEIGHT / 2U));
  REQUIRE(picture.v.size() == picture.u.size());
  // A flat picture comes out flat, within what the encoding changes.
  const uint32_t middle = (HEIGHT / 2U) * WIDTH + WIDTH / 2U;
  CHECK(picture.y[middle] >= 88U);
  CHECK(picture.y[middle] <= 92U);
  CHECK(picture.u[0] >= 126U);
  CHECK(picture.u[0] <= 130U);
}

TEST_CASE("OpenH264Sink: the slot keeps only the newest picture") {
  const auto packets = encode({320U, 240U, 50U, 4U});
  REQUIRE(packets.size() == 4U);
  PictureSlot slot;
  const auto sink = OpenH264Sink::load(IV_OPENH264_LIBRARY, slot, [] {});
  REQUIRE(sink.has_value());
  for (size_t index = 0U; index < packets.size(); ++index) {
    CHECK((*sink)->push(packetOf(packets[index], index == 0U)).has_value());
  }
  Picture picture;
  CHECK(slot.take(picture));
  CHECK_FALSE(slot.take(picture));  // the others were dropped
}

TEST_CASE("OpenH264Sink: a video of another size follows its config") {
  const auto first = encode({320U, 240U, 50U, 1U});
  const auto second = encode({160U, 128U, 200U, 1U});
  PictureSlot slot;
  const auto sink = OpenH264Sink::load(IV_OPENH264_LIBRARY, slot, [] {});
  REQUIRE(sink.has_value());
  Picture picture;
  CHECK((*sink)->push(packetOf(first[0], true)).has_value());
  REQUIRE(slot.take(picture));
  CHECK(picture.width == 320U);
  // The SPS of the second is in its own key frame.
  CHECK((*sink)->push(packetOf(second[0], true)).has_value());
  REQUIRE(slot.take(picture));
  CHECK(picture.width == 160U);
  CHECK(picture.height == 128U);
}

TEST_CASE("OpenH264Sink: a reset starts a new video") {
  const auto packets = encode({320U, 240U, 50U, 1U});
  PictureSlot slot;
  const auto sink = OpenH264Sink::load(IV_OPENH264_LIBRARY, slot, [] {});
  REQUIRE(sink.has_value());
  Picture picture;
  CHECK((*sink)->push(packetOf(packets[0], true)).has_value());
  CHECK(slot.take(picture));
  (*sink)->reset();
  CHECK((*sink)->push(packetOf(packets[0], true)).has_value());
  CHECK(slot.take(picture));
}

TEST_CASE("OpenH264Sink: bytes that are not video end in an error in time") {
  PictureSlot slot;
  const auto sink = OpenH264Sink::load(IV_OPENH264_LIBRARY, slot, [] {});
  REQUIRE(sink.has_value());
  const std::vector<std::byte> junk(200U, std::byte{0x55});
  bool failed = false;
  for (uint32_t attempt = 0U; attempt < 100U && !failed; ++attempt) {
    failed = !(*sink)->push(packetOf(junk, false)).has_value();
  }
  CHECK(failed);
}

}  // namespace iv::platform
