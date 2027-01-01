#pragma once

#include <array>
#include <cstdint>
#include <numeric>
#include <string>

#include "iv/logcat/core/BlockSummary.h"

namespace iv::logcat {

// The three frames of a cached block, in the order they are in the pack.
enum BlockFrame : uint8_t {
  BLOCK_FRAME_META = 0,  // line count, source offset, date, dictionaries
  BLOCK_FRAME_COLUMNS,   // levels, PID, TID and tag numbers, times, lengths
  BLOCK_FRAME_MESSAGES,  // the messages, joined by '\n'
  BLOCK_FRAME_MAX,
};

// What the journal says of one cached block: where its frames are in the pack,
// what part of the source it holds, and a summary of its lines.
struct BlockRecord {
  uint64_t packOffset = 0U;
  std::array<uint32_t, BLOCK_FRAME_MAX> frameSizes{};  // compressed
  uint64_t sourceOffset = 0U;  // where its first line starts in the source
  uint64_t sourceBytes = 0U;   // of its lines, with their line endings
  uint32_t lineCount = 0U;
  BlockSummary summary;  // what the filters may skip it by
  // The earliest and the latest time of day of its logcat lines, in ms, or -1
  // if it has none or they are not written as HH:MM:SS.mmm.
  int32_t earliestMs = -1;
  int32_t latestMs = -1;
  uint64_t tagBloom = 0U;  // two bits for each of its tags
  std::string date;        // of its logcat lines, as written; empty if none

  uint64_t packBytes() const {
    return std::accumulate(frameSizes.begin(), frameSizes.end(), uint64_t{0});
  }
  uint64_t packEnd() const { return packOffset + packBytes(); }
  uint64_t sourceEnd() const { return sourceOffset + sourceBytes; }

  bool operator==(const BlockRecord&) const = default;
};

}  // namespace iv::logcat
