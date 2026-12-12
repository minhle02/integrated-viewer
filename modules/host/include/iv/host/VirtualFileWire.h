#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"

namespace iv::host {

// The messages about the files a host serves, as the wire has them: names and
// paths are UTF-8 text.

// To the process: a file that is served, not complete yet.
struct FileAdded {
  std::string name;
  std::string diskPath;
  std::string identity;
};
// To the process: the file is whole at its path.
struct FileCompleted {
  std::string name;
};
// To the process: the file cannot be had.
struct FileFailed {
  std::string name;
  std::string why;
};
// To the process: the file is no longer served.
struct FileRemoved {
  std::string name;
};
// From the process: an engine waits for this file, which is not complete.
struct FileWanted {
  std::string name;
};

using VirtualFileMessage =
    std::variant<FileAdded, FileCompleted, FileFailed, FileRemoved, FileWanted>;

// The bytes of a VirtualFileMessage: FlatBuffers of schema/virtual_files.fbs.
// Decoding verifies the bytes first: bytes that are not a message, or are one
// of a kind this side does not know, are an error, never a crash.
class VirtualFileWire {
 public:
  static std::vector<std::byte> encode(const VirtualFileMessage& i_message);
  static std::expected<VirtualFileMessage, base::Error> decode(
      std::span<const std::byte> i_bytes);
};

}  // namespace iv::host
