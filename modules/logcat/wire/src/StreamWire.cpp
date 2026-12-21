#include "iv/logcat/wire/StreamWire.h"

#include <flatbuffers/flatbuffers.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "stream_generated.h"

namespace iv::logcat {
namespace {

using Builder = flatbuffers::FlatBufferBuilder;
template <typename T>
using Offset = flatbuffers::Offset<T>;
namespace fb = stream::fb;

base::Error wrong(const std::string_view i_what) {
  return {base::ERROR_CODE_INVALID_ARGUMENT,
          "not a message of streams: " + std::string(i_what)};
}

Offset<flatbuffers::String> text(Builder& o_builder,
                                 const std::string_view i_text) {
  return o_builder.CreateString(i_text.data(), i_text.size());
}

// A path of the CAPTURES volume, with '/' also on Windows: a client in
// WebAssembly splits on nothing else.
Offset<flatbuffers::String> pathText(Builder& o_builder,
                                     const std::filesystem::path& i_path) {
  const std::u8string utf8 = i_path.generic_u8string();
  return o_builder.CreateString(reinterpret_cast<const char*>(utf8.data()),
                                utf8.size());
}

// The path of a file of the CAPTURES volume, or nothing if there is none.
std::optional<ports::FileRef> captureOf(
    const flatbuffers::String* const i_path) {
  if (i_path == nullptr || i_path->size() == 0U) {
    return std::nullopt;
  }
  const std::u8string utf8(reinterpret_cast<const char8_t*>(i_path->data()),
                           i_path->size());
  return ports::FileRef{ports::VOLUME_ID_CAPTURES, std::filesystem::path(utf8)};
}

Offset<fb::StreamError> optionalError(
    Builder& o_builder, const std::optional<base::Error>& i_error) {
  if (!i_error) {
    return {};
  }
  return fb::CreateStreamError(o_builder, static_cast<uint8_t>(i_error->code),
                               text(o_builder, i_error->message));
}

std::vector<std::byte> finish(Builder& o_builder, const fb::Body i_type,
                              const Offset<void> i_body) {
  o_builder.Finish(fb::CreateMessage(o_builder, i_type, i_body),
                   fb::MessageIdentifier());
  const auto bytes = std::as_bytes(
      std::span(o_builder.GetBufferPointer(), o_builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

struct Encoder {
  Builder& builder;

  std::vector<std::byte> operator()(const StartStream& i_start) {
    const auto serial = text(builder, i_start.serial);
    const auto join = i_start.join ? pathText(builder, i_start.join->path)
                                   : Offset<flatbuffers::String>{};
    return finish(
        builder, fb::Body::StartStream,
        fb::CreateStartStream(builder, serial, i_start.ticket, join).Union());
  }
  std::vector<std::byte> operator()(const StopStream&) {
    return finish(builder, fb::Body::StopStream,
                  fb::CreateStopStream(builder).Union());
  }
  std::vector<std::byte> operator()(const RetryDevices&) {
    return finish(builder, fb::Body::RetryDevices,
                  fb::CreateRetryDevices(builder).Union());
  }
  std::vector<std::byte> operator()(const DeviceList& i_list) {
    std::vector<Offset<fb::Device>> devices;
    devices.reserve(i_list.devices.size());
    for (const ports::Device& device : i_list.devices) {
      const auto serial = text(builder, device.serial);
      devices.push_back(fb::CreateDevice(
          builder, serial, static_cast<fb::DeviceStatus>(device.status)));
    }
    const auto list = builder.CreateVector(devices);
    const auto error = optionalError(builder, i_list.error);
    return finish(builder, fb::Body::DevicesChanged,
                  fb::CreateDevicesChanged(builder, list, error).Union());
  }
  std::vector<std::byte> operator()(const StreamChanged& i_changed) {
    const auto path = pathText(builder, i_changed.file.path);
    const auto error = optionalError(builder, i_changed.error);
    return finish(builder, fb::Body::StreamChanged,
                  fb::CreateStreamChanged(
                      builder, i_changed.ticket,
                      static_cast<fb::StreamStatus>(i_changed.status), error,
                      path, static_cast<fb::JoinState>(i_changed.join))
                      .Union());
  }
};

// A value of the wire that is an api enum, or nothing if it is not one.
template <typename Api, typename From>
std::optional<Api> enumOf(const From i_wire, const Api i_max) {
  const auto raw = static_cast<uint8_t>(i_wire);
  if (raw >= static_cast<uint8_t>(i_max)) {
    return std::nullopt;
  }
  return static_cast<Api>(raw);
}

std::expected<std::optional<base::Error>, base::Error> errorOf(
    const fb::StreamError* const i_error) {
  if (i_error == nullptr) {
    return std::optional<base::Error>{};
  }
  const auto code = enumOf(i_error->code(), base::ERROR_CODE_MAX);
  if (!code) {
    return std::unexpected(wrong("no such error code"));
  }
  return std::optional<base::Error>{
      base::Error{*code, i_error->message()->str()}};
}

std::expected<StreamMessage, base::Error> devicesOf(
    const fb::DevicesChanged& i_body) {
  DeviceList list;
  if (const auto* const devices = i_body.devices()) {
    list.devices.reserve(devices->size());
    for (const fb::Device* const device : *devices) {
      const auto status = enumOf(device->status(), ports::DEVICE_STATUS_MAX);
      if (!status) {
        return std::unexpected(wrong("no such device status"));
      }
      list.devices.push_back({device->serial()->str(), *status});
    }
  }
  auto error = errorOf(i_body.error());
  if (!error) {
    return std::unexpected(std::move(error.error()));
  }
  list.error = std::move(*error);
  return StreamMessage{StreamEvent{std::move(list)}};
}

std::expected<StreamMessage, base::Error> changedOf(
    const fb::StreamChanged& i_body) {
  StreamChanged changed;
  changed.ticket = i_body.ticket();
  const auto status = enumOf(i_body.status(), STREAM_STATUS_MAX);
  if (!status) {
    return std::unexpected(wrong("no such stream status"));
  }
  changed.status = *status;
  auto error = errorOf(i_body.error());
  if (!error) {
    return std::unexpected(std::move(error.error()));
  }
  changed.error = std::move(*error);
  if (const auto file = captureOf(i_body.file_path())) {
    changed.file = *file;
  }
  const auto join = enumOf(i_body.join(), JOIN_STATE_MAX);
  if (!join) {
    return std::unexpected(wrong("no such join state"));
  }
  changed.join = *join;
  return StreamMessage{StreamEvent{std::move(changed)}};
}

}  // namespace

std::vector<std::byte> StreamWire::encode(const StreamRequest& i_request) {
  Builder builder;
  return std::visit(Encoder{builder}, i_request);
}

std::vector<std::byte> StreamWire::encode(const StreamEvent& i_event) {
  Builder builder;
  return std::visit(Encoder{builder}, i_event);
}

std::expected<StreamMessage, base::Error> StreamWire::decode(
    const std::span<const std::byte> i_bytes) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_bytes.data());
  flatbuffers::Verifier verifier(data, i_bytes.size());
  if (!fb::VerifyMessageBuffer(verifier)) {
    return std::unexpected(wrong("the bytes are not a message"));
  }
  const auto* const message = flatbuffers::GetRoot<fb::Message>(data);
  switch (message->body_type()) {
    case fb::Body::StartStream: {
      const auto* const body = message->body_as_StartStream();
      return StreamMessage{
          StreamRequest{StartStream{body->serial()->str(), body->ticket(),
                                    captureOf(body->join_path())}}};
    }
    case fb::Body::StopStream:
      return StreamMessage{StreamRequest{StopStream{}}};
    case fb::Body::RetryDevices:
      return StreamMessage{StreamRequest{RetryDevices{}}};
    case fb::Body::DevicesChanged:
      return devicesOf(*message->body_as_DevicesChanged());
    case fb::Body::StreamChanged:
      return changedOf(*message->body_as_StreamChanged());
    default:
      break;
  }
  return std::unexpected(wrong("a message of a kind not known"));
}

}  // namespace iv::logcat
