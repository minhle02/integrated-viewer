#include "iv/host/VirtualFileWire.h"

#include <flatbuffers/flatbuffers.h>

#include <string_view>
#include <type_traits>
#include <utility>

#include "virtual_files_generated.h"

namespace iv::host {
namespace {

using Builder = flatbuffers::FlatBufferBuilder;
template <typename T>
using Offset = flatbuffers::Offset<T>;

Offset<flatbuffers::String> text(Builder& o_builder,
                                 const std::string_view i_text) {
  return o_builder.CreateString(i_text.data(), i_text.size());
}

struct Encoder {
  Builder& builder;

  std::pair<fb::Body, Offset<void>> operator()(const FileAdded& i_added) {
    const auto name = text(builder, i_added.name);
    const auto path = text(builder, i_added.diskPath);
    const auto identity = text(builder, i_added.identity);
    return {fb::Body::FileAdded,
            fb::CreateFileAdded(builder, name, path, identity).Union()};
  }
  std::pair<fb::Body, Offset<void>> operator()(const FileCompleted& i_done) {
    return {
        fb::Body::FileCompleted,
        fb::CreateFileCompleted(builder, text(builder, i_done.name)).Union()};
  }
  std::pair<fb::Body, Offset<void>> operator()(const FileFailed& i_failed) {
    const auto name = text(builder, i_failed.name);
    const auto why = text(builder, i_failed.why);
    return {fb::Body::FileFailed,
            fb::CreateFileFailed(builder, name, why).Union()};
  }
  std::pair<fb::Body, Offset<void>> operator()(const FileRemoved& i_removed) {
    return {
        fb::Body::FileRemoved,
        fb::CreateFileRemoved(builder, text(builder, i_removed.name)).Union()};
  }
  std::pair<fb::Body, Offset<void>> operator()(const FileWanted& i_wanted) {
    return {
        fb::Body::FileWanted,
        fb::CreateFileWanted(builder, text(builder, i_wanted.name)).Union()};
  }
};

}  // namespace

std::vector<std::byte> VirtualFileWire::encode(
    const VirtualFileMessage& i_message) {
  Builder builder;
  const auto [type, body] = std::visit(Encoder{builder}, i_message);
  builder.Finish(fb::CreateMessage(builder, type, body),
                 fb::MessageIdentifier());
  const auto bytes =
      std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

std::expected<VirtualFileMessage, base::Error> VirtualFileWire::decode(
    const std::span<const std::byte> i_bytes) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_bytes.data());
  flatbuffers::Verifier verifier(data, i_bytes.size());
  if (!fb::VerifyMessageBuffer(verifier)) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "not a message about files"});
  }
  const auto* const message = flatbuffers::GetRoot<fb::Message>(data);
  switch (message->body_type()) {
    case fb::Body::FileAdded: {
      const auto* const body = message->body_as_FileAdded();
      return FileAdded{body->name()->str(), body->disk_path()->str(),
                       body->identity()->str()};
    }
    case fb::Body::FileCompleted:
      return FileCompleted{message->body_as_FileCompleted()->name()->str()};
    case fb::Body::FileFailed: {
      const auto* const body = message->body_as_FileFailed();
      return FileFailed{body->name()->str(), body->why()->str()};
    }
    case fb::Body::FileRemoved:
      return FileRemoved{message->body_as_FileRemoved()->name()->str()};
    case fb::Body::FileWanted:
      return FileWanted{message->body_as_FileWanted()->name()->str()};
    default:
      break;
  }
  return std::unexpected(
      base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                  "a message about files of a kind not known"});
}

}  // namespace iv::host
