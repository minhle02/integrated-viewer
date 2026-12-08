#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <vector>

#include "BlockRecord.h"
#include "iv/base/Error.h"
#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// A block made ready for the cache.
struct EncodedBlock {
  std::vector<std::byte> bytes;  // the three frames, one after another
  BlockRecord record;            // all of it but packOffset
};

// How much of a block to decode.
enum DecodePart : uint8_t {
  DECODE_COLUMNS = 0,  // all but the messages, which are left empty
  DECODE_ALL,
};

// The lines of a block decoded from the cache. They point into the block's own
// buffers, which a move keeps where they are.
struct DecodedBlock {
  std::vector<LogLine> lines;     // with no text: it is not kept
  std::vector<uint32_t> lengths;  // of each line in the source, with its ending
  uint64_t sourceOffset = 0U;

  // What the lines point into.
  std::array<std::vector<std::byte>, BLOCK_FRAME_MAX> raw;
  std::vector<char> clocks;
};

// Turns the parsed lines of a block into its three frames, each compressed
// with zstd, and back. A block is complete on its own.
//
// The lines' fields are kept, not their spacing: the date once per block, the
// time of day as differences in ms, PIDs, TIDs and tags as numbers into
// dictionaries of the block. A block whose clocks are not all HH:MM:SS.mmm
// keeps them as written instead.
//
// It keeps zstd's state and its buffers between blocks, so give each thread
// its own.
class BlockCodec {
 public:
  BlockCodec();
  BlockCodec(BlockCodec&& i_other) noexcept;
  BlockCodec& operator=(BlockCodec&& i_other) noexcept;
  ~BlockCodec();

  // i_lengths are those of the lines in the source, with their line endings.
  // Fails if the logcat lines are not all of one date: a block holds one.
  std::expected<EncodedBlock, base::Error> encode(
      std::span<const LogLine> i_lines, std::span<const uint32_t> i_lengths,
      uint64_t i_sourceOffset);

  // How many of the block's bytes in the pack decoding this part needs: the
  // frames from its start up to the last one used.
  static uint64_t bytesFor(const BlockRecord& i_record, DecodePart i_part);

  // i_frames are the block's bytes in the pack, as i_record says, or only as
  // many as bytesFor says for the part. Fails if they are not a block.
  std::expected<void, base::Error> decode(std::span<const std::byte> i_frames,
                                          const BlockRecord& i_record,
                                          DecodePart i_part,
                                          DecodedBlock& o_block);

 private:
  struct Zstd;

  std::expected<void, base::Error> compress(std::span<const std::byte> i_raw,
                                            std::vector<std::byte>& o_out);
  std::expected<void, base::Error> decompress(
      std::span<const std::byte> i_frame, std::vector<std::byte>& o_raw);

  std::unique_ptr<Zstd> m_zstd;  // made when first needed
  std::array<std::vector<std::byte>, BLOCK_FRAME_MAX> m_raw;
};

}  // namespace iv::logcat
