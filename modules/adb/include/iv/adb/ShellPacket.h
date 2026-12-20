#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace iv::adb {

// What a packet of shell protocol 2 is for.
enum ShellPacketId : uint8_t {
  SHELL_PACKET_ID_STDIN = 0,
  SHELL_PACKET_ID_STDOUT,
  SHELL_PACKET_ID_STDERR,
  SHELL_PACKET_ID_EXIT,  // one byte: the exit code
  SHELL_PACKET_ID_CLOSE_STDIN,
  SHELL_PACKET_ID_WINDOW_SIZE,  // text: "<rows>x<cols>,0x0"
  SHELL_PACKET_ID_MAX,
};

// One packet: the id, then the data.
struct ShellPacketData {
  ShellPacketId id = SHELL_PACKET_ID_STDIN;
  std::vector<std::byte> data;
};

// The packets of shell protocol 2: one byte of id, four bytes of length
// (little-endian), then the data. It does no I/O.
class ShellPacket {
 public:
  // The bytes of one packet.
  static std::vector<std::byte> encode(const ShellPacketId i_id,
                                       const std::span<const std::byte> i_data);

  // The packet that gives the pty a new size.
  static std::vector<std::byte> windowSize(const uint16_t i_cols,
                                           const uint16_t i_rows);
};

// Cuts a stream of bytes into packets. A packet that is cut across two feeds is
// kept for the next.
class ShellPacketReader {
 public:
  void feed(const std::span<const std::byte> i_bytes);

  // The oldest whole packet, or nothing if more bytes are needed. An id that
  // is not known is skipped.
  std::optional<ShellPacketData> next();

 private:
  std::vector<std::byte> m_pending;
  size_t m_taken = 0U;  // of m_pending, already given out
};

}  // namespace iv::adb
