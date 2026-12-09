#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "BlockRecord.h"
#include "iv/base/Error.h"
#include "iv/logcat/core/ColumnSource.h"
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

// Which columns of a block to decode into a ColumnBlock. The levels are always
// decoded, as are the dictionaries.
struct ColumnParts {
  std::array<bool, COLUMN_FIELD_MAX> fields{};  // the numbers of each field
  bool messages = false;  // needs the messages frame as well
  bool clocks = false;    // the times of day
  bool lengths = false;   // of the lines in the source

  // Every column, as a whole line needs.
  static ColumnParts all() { return {{true, true, true}, true, true, true}; }

  // The frames of the block that decoding these takes.
  DecodePart frames() const { return messages ? DECODE_ALL : DECODE_COLUMNS; }
};

// A block of the cache decoded into one array for each column, rather than
// one struct for each line, so that a filter on the levels or on a field with
// a dictionary looks only at what it needs. A line is built from it, for the
// few that need one, by line().
//
// It points into its own buffers, which a move keeps where they are, and is
// reused: decoding into it again keeps its memory.
struct ColumnBlock final : ColumnSource {
  size_t lineCount = 0U;
  uint64_t sourceOffset = 0U;
  std::string_view date;  // of its logcat lines
  ColumnParts parts;      // what was decoded

  std::vector<uint8_t> levels;  // a LogLevel for each line
  // For each field decoded, a number into its dictionary for each line, or
  // NO_FIELD_NUMBER for a line that is not logcat. Empty if not decoded.
  std::array<std::vector<uint32_t>, COLUMN_FIELD_MAX> numbers;
  std::array<std::vector<std::string_view>, COLUMN_FIELD_MAX> dictionaries;

  // Decoded with clocks. The times are in ms of the day, or as written if the
  // block keeps them so.
  bool clocksAsText = false;
  std::vector<int32_t> clockMs;
  std::vector<std::string_view> clockTexts;

  // Decoded with lengths: those of the lines in the source, with their endings.
  std::vector<uint32_t> lengths;

  // Decoded with messages: the frame, and where each line's message is in it.
  std::string_view messages;
  std::vector<uint32_t> messageStarts;
  std::vector<uint32_t> messageEnds;

  // What the views above point into.
  std::array<std::vector<std::byte>, BLOCK_FRAME_MAX> raw;

  // The message of a line, if messages were decoded.
  std::string_view message(const size_t i_line) const {
    return messages.substr(messageStarts[i_line],
                           messageEnds[i_line] - messageStarts[i_line]);
  }

  // The line as BlockCodec::decode gives it, with the fields that were
  // decoded: those that were not are empty. o_clock holds the time of day's
  // text, which the line points into, so it must stay as long as the line is
  // used. A line that is not logcat has only its message, which is its text.
  LogLine line(size_t i_line, std::array<char, CLOCK_TEXT_SIZE>& o_clock) const;

  // For the filters, which read the columns as they are.
  size_t columnLineCount() const override { return lineCount; }
  ColumnSet columnsDecoded() const override {
    return {parts.fields, parts.messages, parts.clocks};
  }
  std::span<const uint8_t> columnLevels() const override { return levels; }
  std::span<const uint32_t> columnNumbers(
      const ColumnField i_field) const override {
    return numbers[i_field];
  }
  std::span<const std::string_view> columnDictionary(
      const ColumnField i_field) const override {
    return dictionaries[i_field];
  }
  std::string_view columnMessage(const size_t i_line) const override {
    return message(i_line);
  }
  std::string_view columnMessages() const override { return messages; }
  std::span<const uint32_t> columnMessageStarts() const override {
    return messageStarts;
  }
  std::span<const uint32_t> columnMessageEnds() const override {
    return messageEnds;
  }
  LogLine columnLine(
      const size_t i_line,
      std::array<char, CLOCK_TEXT_SIZE>& o_clock) const override {
    return line(i_line, o_clock);
  }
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

  // As bytesFor, for the frames that decoding these parts takes.
  static uint64_t bytesFor(const BlockRecord& i_record,
                           const ColumnParts& i_parts) {
    return bytesFor(i_record, i_parts.frames());
  }

  // Decodes the columns asked for into o_block, and no others: the lines are
  // not made. i_frames are as for decode, for the frames i_parts needs. Fails
  // if they are not a block.
  std::expected<void, base::Error> decodeColumns(
      std::span<const std::byte> i_frames, const BlockRecord& i_record,
      const ColumnParts& i_parts, ColumnBlock& o_block);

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
