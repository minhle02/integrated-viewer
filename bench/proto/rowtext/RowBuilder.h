// Rows of text from the columns of a cached block: a prototype, to measure
// whether SIMD (Highway) helps. Not product code.
//
// The rows are what LogLineReconstructor::build makes of each line, joined by
// '\n' in one buffer, with where each starts:
//
//   <date> <clock> <pid> <tid> <level> <tag>: <message>
//
// one space between the parts that are not empty. A line that is not logcat is
// its message.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

#include "cache/BlockCodec.h"

namespace iv::proto {

// Room past the last row, for a copy that rounds its size up to a vector.
inline constexpr size_t ROW_SLACK = 512U;

struct RowsOut {
  std::vector<char> text;  // the rows, each with its '\n'; kept between calls
  size_t size = 0U;        // bytes of text that are rows
  std::vector<uint32_t> starts;  // where each row starts, and the end
};

// The rows by the code the filters use now: a LogLine for each line, and
// LogLineReconstructor::build.
void rowsReference(const logcat::ColumnBlock& i_block, RowsOut& o_out);
// The same without a LogLine: two passes over the columns, one for the sizes
// and one to write, with memcpy for the texts.
void rowsScalar(const logcat::ColumnBlock& i_block, RowsOut& o_out);
// The same, with the texts copied in blocks of 16 bytes by plain C++: the
// technique of the next, without Highway, to see what Highway adds.
void rowsWide16(const logcat::ColumnBlock& i_block, RowsOut& o_out);
// The same, with the texts copied by vectors of Highway, in a function chosen
// when the program starts for the CPU it runs on.
void rowsHighway(const logcat::ColumnBlock& i_block, RowsOut& o_out);
// The instruction set rowsHighway uses.
const char* highwayTargetName();

namespace detail {

constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

// "00" to "99", two bytes each.
struct DigitPairs {
  char pairs[200];
  constexpr DigitPairs() : pairs() {
    for (int value = 0; value < 100; ++value) {
      pairs[value * 2] = static_cast<char>('0' + value / 10);
      pairs[value * 2 + 1] = static_cast<char>('0' + value % 10);
    }
  }
};
inline constexpr DigitPairs DIGITS;

// HH:MM:SS.mmm of a time of day in ms, as BlockCodec writes it.
inline void writeClock(const uint32_t i_ms, char* const o_out) {
  const uint32_t seconds = i_ms / 1000U;
  const uint32_t ms = i_ms - seconds * 1000U;
  const uint32_t hours = seconds / 3600U % 100U;
  const uint32_t minutes = seconds / 60U % 60U;
  const uint32_t rest = seconds % 60U;
  std::memcpy(o_out, DIGITS.pairs + hours * 2U, 2U);
  o_out[2] = ':';
  std::memcpy(o_out + 3, DIGITS.pairs + minutes * 2U, 2U);
  o_out[5] = ':';
  std::memcpy(o_out + 6, DIGITS.pairs + rest * 2U, 2U);
  o_out[8] = '.';
  o_out[9] = static_cast<char>('0' + ms / 100U);
  std::memcpy(o_out + 10, DIGITS.pairs + (ms % 100U) * 2U, 2U);
}

// What copies the bytes of a text: plain memcpy.
struct MemcpyCopy {
  void operator()(char* const o_to, const char* const i_from,
                  const size_t i_size, const char* /*i_end*/) const {
    std::memcpy(o_to, i_from, i_size);
  }
};

// The rows of a block whose columns are all decoded, with the texts copied by
// i_copy(to, from, size, endOfWhatFromPointsInto).
template <class Copy>
void buildRows(const logcat::ColumnBlock& i_block, RowsOut& o_out,
               const Copy& i_copy) {
  using logcat::COLUMN_FIELD_MAX;
  const size_t lines = i_block.lineCount;
  const std::string_view date = i_block.date;

  // The length of each text of a dictionary.
  std::array<std::vector<uint32_t>, COLUMN_FIELD_MAX> lengths;
  for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
    const auto& dictionary = i_block.dictionaries[field];
    lengths[field].resize(dictionary.size());
    for (size_t entry = 0U; entry < dictionary.size(); ++entry) {
      lengths[field][entry] = static_cast<uint32_t>(dictionary[entry].size());
    }
  }

  // The first pass: where each row starts.
  o_out.starts.resize(lines + 1U);
  size_t total = 0U;
  for (size_t line = 0U; line < lines; ++line) {
    o_out.starts[line] = static_cast<uint32_t>(total);
    size_t size = i_block.messageEnds[line] - i_block.messageStarts[line];
    if (i_block.levels[line] != logcat::LOG_LEVEL_UNKNOWN) {
      const uint32_t pid = lengths[0][i_block.numbers[0][line]];
      const uint32_t tid = lengths[1][i_block.numbers[1][line]];
      const uint32_t tag = lengths[2][i_block.numbers[2][line]];
      // date, space, clock, space, level, the parts that are there, and the
      // ':' after the tag, after a space when there is no tag
      const size_t message = size;
      size = date.size() + 1U + logcat::CLOCK_TEXT_SIZE + 2U +
             (pid != 0U ? 1U + pid : 0U) + (tid != 0U ? 1U + tid : 0U) + 1U +
             tag + 1U + (message != 0U ? 1U + message : 0U);
    }
    total += size + 1U;
  }
  o_out.starts[lines] = static_cast<uint32_t>(total);
  o_out.size = total;
  if (o_out.text.size() < total + ROW_SLACK) {
    o_out.text.resize(total + ROW_SLACK);
  }

  // The second pass: write them.
  const char* const messages = i_block.messages.data();
  const char* const messagesEnd = messages + i_block.messages.size();
  const char* const metaEnd =
      reinterpret_cast<const char*>(
          i_block.raw[logcat::BLOCK_FRAME_META].data()) +
      i_block.raw[logcat::BLOCK_FRAME_META].size();
  char* out = o_out.text.data();
  for (size_t line = 0U; line < lines; ++line) {
    char* put = out + o_out.starts[line];
    const size_t messageSize =
        i_block.messageEnds[line] - i_block.messageStarts[line];
    const char* const message = messages + i_block.messageStarts[line];
    const uint8_t level = i_block.levels[line];
    if (level == logcat::LOG_LEVEL_UNKNOWN) {
      i_copy(put, message, messageSize, messagesEnd);
      put += messageSize;
    } else {
      std::memcpy(put, date.data(), date.size());
      put += date.size();
      *put++ = ' ';
      writeClock(static_cast<uint32_t>(i_block.clockMs[line]), put);
      put += logcat::CLOCK_TEXT_SIZE;
      for (size_t field = 0U; field < 2U; ++field) {  // pid, tid
        const std::string_view text =
            i_block.dictionaries[field][i_block.numbers[field][line]];
        if (!text.empty()) {
          *put++ = ' ';
          i_copy(put, text.data(), text.size(), metaEnd);
          put += text.size();
        }
      }
      *put++ = ' ';
      *put++ = LEVEL_LETTERS[level];
      const std::string_view tag =
          i_block.dictionaries[2][i_block.numbers[2][line]];
      *put++ = ' ';
      if (!tag.empty()) {
        i_copy(put, tag.data(), tag.size(), metaEnd);
        put += tag.size();
      }
      *put++ = ':';
      if (messageSize != 0U) {
        *put++ = ' ';
        i_copy(put, message, messageSize, messagesEnd);
        put += messageSize;
      }
    }
    *put = '\n';
  }
}

}  // namespace detail
}  // namespace iv::proto
