#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"

namespace iv::adb {

// The part of the sync service that copies a file to a device, as bytes. It
// does no I/O.
//
// After the service "sync:" is open, write encode() and read until reply()
// says more.
class SyncPush {
 public:
  // The largest piece of data in one DATA message that the service takes.
  static constexpr size_t MAX_DATA = size_t{64} << 10U;

  /**
   * @brief The messages that copy a file: SEND, then DATA for each piece of at
   *        most MAX_DATA bytes, then DONE.
   *
   * @param i_mode The permissions of the new file, such as 0644.
   * @param i_modified When the file was changed, in seconds since 1970.
   */
  static std::vector<std::byte> encode(const std::string_view i_remotePath,
                                       const uint32_t i_mode,
                                       const std::span<const std::byte> i_bytes,
                                       const uint32_t i_modified);

  // The same messages, a part at a time, for a file that is read in pieces:
  // SEND once, DATA for each piece of at most MAX_DATA bytes, then DONE. Each
  // adds to o_out.
  static void addSend(std::vector<std::byte>& o_out,
                      std::string_view i_remotePath, uint32_t i_mode);
  static void addData(std::vector<std::byte>& o_out,
                      std::span<const std::byte> i_piece);
  static void addDone(std::vector<std::byte>& o_out, uint32_t i_modified);

  /**
   * @brief Reads the answer to a copy.
   *
   * @param i_bytes Everything that arrived since encode() was written.
   * @return Nothing while the answer is not whole. Otherwise whether the device
   *         took the file, with the device's reason if it did not.
   */
  static std::optional<std::expected<void, base::Error>> reply(
      const std::span<const std::byte> i_bytes);
};

}  // namespace iv::adb
