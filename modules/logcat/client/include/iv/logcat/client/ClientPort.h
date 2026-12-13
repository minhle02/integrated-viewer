#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::logcat {

// The kinds of the host program's frames. The values are those of
// iv/host/Frame.h, which is not here: a client is not a host.
enum FrameKind : uint8_t {
  FRAME_KIND_ENGINE_MESSAGE = 0,        // a Message of logcat.fbs
  FRAME_KIND_VIRTUAL_FILE_MESSAGE = 1,  // not used by a client
  FRAME_KIND_LOG_MESSAGE = 2,           // not used by a client
  FRAME_KIND_STREAM_MESSAGE = 3,        // a Message of stream.fbs
  FRAME_KIND_MAX,
};

// What the client asks of whatever holds it. Every call is made on the
// client's thread, and none may call back into the client before it returns,
// but state(). What is answered later is answered on that thread.
class ClientPort {
 public:
  // None if the choice was given up.
  using FilesChosen = std::function<void(std::vector<std::filesystem::path>)>;
  using FileNamed = std::function<void(std::optional<std::filesystem::path>)>;
  // The bytes written, or why not.
  using FileCopied = std::function<void(std::expected<uint64_t, base::Error>)>;

  virtual ~ClientPort() = default;

  // A section of the state has changed: a State of view.fbs.
  virtual void state(std::span<const std::byte> i_state) = 0;

  // A message for the program that runs the engine.
  virtual void toProgram(const FrameKind i_kind,
                         std::span<const std::byte> i_message) = 0;

  // Call AppClient::pump in a later task, once, however often this is asked.
  virtual void schedulePump() = 0;

  virtual void chooseFiles(FilesChosen i_done) = 0;

  virtual void chooseSaveFile(const std::string& i_suggestedName,
                              FileNamed i_done) = 0;

  virtual void copyFile(const std::filesystem::path& i_source,
                        const std::filesystem::path& i_destination,
                        FileCopied i_done) = 0;

  // Text in UTF-8, or the bytes of lines as they are.
  virtual void setClipboard(const std::string& i_text) = 0;
};

}  // namespace iv::logcat
