#include "iv/scrcpy/shared/HelperMessages.h"

#include <flatbuffers/flatbuffers.h>

#include <type_traits>
#include <utility>

#include "tunnel_generated.h"

namespace iv::scrcpy {
namespace {

namespace fb = iv::tunnel::fb;

static_assert(static_cast<uint8_t>(fb::TouchAction::Move) ==
                  TOUCH_ACTION_MOVE &&
              static_cast<uint8_t>(fb::TouchAction::MAX) + 1 ==
                  TOUCH_ACTION_MAX);
static_assert(static_cast<uint8_t>(fb::KeyAction::Up) == KEY_ACTION_UP &&
              static_cast<uint8_t>(fb::KeyAction::MAX) + 1 == KEY_ACTION_MAX);

// The reactor writes the real one in its place, so it must be in the message,
// which the default of the field is not.
constexpr uint32_t ANY_CHANNEL = 1U;

template <class Body>
std::vector<std::byte> finish(flatbuffers::FlatBufferBuilder& o_builder,
                              const flatbuffers::Offset<Body> i_body) {
  fb::FinishMessageBuffer(
      o_builder,
      fb::CreateMessage(o_builder, ANY_CHANNEL,
                        fb::BodyTraits<Body>::enum_value, i_body.Union()));
  const auto bytes = std::as_bytes(
      std::span(o_builder.GetBufferPointer(), o_builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

// The member of the union, and its table.
template <class Table>
std::pair<fb::Input, flatbuffers::Offset<void>> member(
    const flatbuffers::Offset<Table> i_table) {
  // A copy: the trait has no definition to refer to.
  constexpr fb::Input TYPE = fb::InputTraits<Table>::enum_value;
  return {TYPE, i_table.Union()};
}

std::string textOf(const flatbuffers::String* const i_text) {
  return i_text == nullptr ? std::string() : i_text->str();
}

HelperDisplays displaysOf(const fb::Displays& i_reply) {
  HelperDisplays out;
  const auto* const displays = i_reply.displays();
  if (displays == nullptr) {
    return out;
  }
  for (const fb::Display* const one : *displays) {
    std::string device = textOf(one->device());
    out.displays.push_back({.id = one->id(),
                            .width = one->width(),
                            .height = one->height(),
                            .device = device.empty()
                                          ? std::nullopt
                                          : std::optional(std::move(device))});
  }
  return out;
}

HelperPacket packetOf(const fb::MirrorPacket& i_packet) {
  const auto bytes = std::as_bytes(
      std::span(i_packet.data()->data(), i_packet.data()->size()));
  return {.bytes = {bytes.begin(), bytes.end()},
          .isKeyFrame = i_packet.key_frame(),
          .pts = i_packet.pts()};
}

}  // namespace

std::vector<std::byte> HelperMessages::listDisplays(
    const std::string_view i_serial) {
  flatbuffers::FlatBufferBuilder builder;
  return finish(
      builder, fb::CreateListDisplays(builder, builder.CreateString(i_serial)));
}

std::vector<std::byte> HelperMessages::openMirror(
    const std::string_view i_serial, const uint32_t i_displayId) {
  flatbuffers::FlatBufferBuilder builder;
  return finish(builder,
                fb::CreateOpenMirror(builder, builder.CreateString(i_serial),
                                     i_displayId));
}

std::vector<std::byte> HelperMessages::input(const ControlMessage& i_message) {
  flatbuffers::FlatBufferBuilder builder;
  const auto [type, input] = std::visit(
      [&builder](const auto& i_one) {
        using Kind = std::decay_t<decltype(i_one)>;
        if constexpr (std::is_same_v<Kind, Touch>) {
          // Signed, so that the finger of the mouse is -2.
          return member(fb::CreateTouch(
              builder, static_cast<fb::TouchAction>(i_one.action),
              static_cast<int64_t>(i_one.pointerId), i_one.x, i_one.y,
              i_one.videoWidth, i_one.videoHeight));
        } else if constexpr (std::is_same_v<Kind, Scroll>) {
          return member(fb::CreateScroll(builder, i_one.x, i_one.y,
                                         i_one.videoWidth, i_one.videoHeight,
                                         i_one.dx, i_one.dy, i_one.buttons));
        } else if constexpr (std::is_same_v<Kind, InjectKeycode>) {
          return member(fb::CreateKey(builder,
                                      static_cast<fb::KeyAction>(i_one.action),
                                      i_one.keycode, i_one.repeat, i_one.meta));
        } else if constexpr (std::is_same_v<Kind, InjectText>) {
          return member(
              fb::CreateText(builder, builder.CreateString(i_one.utf8)));
        } else {
          static_assert(std::is_same_v<Kind, BackOrScreenOn>);
          return member(fb::CreateBackOrScreenOn(
              builder, static_cast<fb::KeyAction>(i_one.action)));
        }
      },
      i_message);
  return finish(builder, fb::CreateMirrorInput(builder, type, input));
}

std::vector<std::byte> HelperMessages::requestKeyFrame() {
  flatbuffers::FlatBufferBuilder builder;
  return finish(builder, fb::CreateRequestKeyFrame(builder));
}

std::optional<HelperMessage> HelperMessages::read(
    const std::span<const std::byte> i_message) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_message.data());
  flatbuffers::Verifier verifier(data, i_message.size());
  if (!fb::VerifyMessageBuffer(verifier)) {
    return std::nullopt;
  }
  const fb::Message& message = *fb::GetMessage(data);
  if (const auto* const packet = message.body_as_MirrorPacket()) {
    return packetOf(*packet);
  }
  if (const auto* const sized = message.body_as_MirrorSized()) {
    return HelperSized{.width = sized->width(), .height = sized->height()};
  }
  if (const auto* const started = message.body_as_MirrorStarted()) {
    return HelperStarted{.deviceName = textOf(started->device_name()),
                         .width = started->width(),
                         .height = started->height()};
  }
  if (const auto* const displays = message.body_as_Displays()) {
    return displaysOf(*displays);
  }
  if (const auto* const failed = message.body_as_Failed()) {
    return HelperFailed{.reason = textOf(failed->reason())};
  }
  return std::nullopt;
}

}  // namespace iv::scrcpy
