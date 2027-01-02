#pragma once

#include <flatbuffers/flatbuffers.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "tunnel_generated.h"

namespace iv::scrcpy {

// The messages of the helper of a mirror source, for the tests.
class TunnelMessages {
 public:
  using Bytes = std::vector<std::byte>;

  static Bytes started(const uint32_t i_width, const uint32_t i_height) {
    flatbuffers::FlatBufferBuilder builder;
    return finish(builder, tunnel::fb::CreateMirrorStarted(
                               builder, builder.CreateString("Pixel"), i_width,
                               i_height));
  }
  static Bytes sized(const uint32_t i_width, const uint32_t i_height) {
    flatbuffers::FlatBufferBuilder builder;
    return finish(builder,
                  tunnel::fb::CreateMirrorSized(builder, i_width, i_height));
  }
  static Bytes packet(const std::string& i_data, const bool i_isKeyFrame,
                      const uint64_t i_pts) {
    flatbuffers::FlatBufferBuilder builder;
    const auto data = builder.CreateVector(
        reinterpret_cast<const uint8_t*>(i_data.data()), i_data.size());
    return finish(builder, tunnel::fb::CreateMirrorPacket(builder, data,
                                                          i_isKeyFrame, i_pts));
  }
  static Bytes failed(const std::string& i_reason) {
    flatbuffers::FlatBufferBuilder builder;
    return finish(builder, tunnel::fb::CreateFailed(
                               builder, builder.CreateString(i_reason)));
  }
  // Display 2 with no name, then the built-in screen.
  static Bytes displays() {
    flatbuffers::FlatBufferBuilder builder;
    const std::vector<flatbuffers::Offset<tunnel::fb::Display>> all{
        tunnel::fb::CreateDisplay(builder, 2U, 640U, 480U),
        tunnel::fb::CreateDisplay(builder, 0U, 800U, 1336U,
                                  builder.CreateString("Built-in Screen"))};
    return finish(builder, tunnel::fb::CreateDisplays(
                               builder, builder.CreateVector(all)));
  }

  // What the app sent.
  static const tunnel::fb::Message& read(const Bytes& i_bytes) {
    return *tunnel::fb::GetMessage(i_bytes.data());
  }

 private:
  template <class Body>
  static Bytes finish(flatbuffers::FlatBufferBuilder& o_builder,
                      const flatbuffers::Offset<Body> i_body) {
    constexpr tunnel::fb::Body TYPE = tunnel::fb::BodyTraits<Body>::enum_value;
    tunnel::fb::FinishMessageBuffer(
        o_builder,
        tunnel::fb::CreateMessage(o_builder, 5U, TYPE, i_body.Union()));
    const auto bytes = std::as_bytes(
        std::span(o_builder.GetBufferPointer(), o_builder.GetSize()));
    return {bytes.begin(), bytes.end()};
  }
};

}  // namespace iv::scrcpy
