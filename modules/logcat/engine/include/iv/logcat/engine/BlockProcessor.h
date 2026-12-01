#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/TextMatcher.h"
#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/Row.h"
#include "iv/ports/ByteSource.h"

namespace iv::logcat {

// The work on one block. It keeps nothing between calls, so any thread may use
// it.
class BlockProcessor {
 public:
  // Indexes the lines of a block and marks the visible ones: those that parse
  // and that the filters show. i_bytes must hold whole lines, as BlockReader
  // returns them. o_filters is used for searching, so no other thread may use
  // it meanwhile.
  static FilteredBlock filterBlock(const BlockPosition& i_position,
                                   const std::span<const std::byte> i_bytes,
                                   FilterEvaluator& o_filters);

  // The block with only the rows of i_block whose line the pattern is found in.
  // A line is searched as written, without its line ending. i_bytes are those
  // of i_block. No other thread may use i_pattern meanwhile.
  static FilteredBlock searchBlock(const FilteredBlock& i_block,
                                   const std::span<const std::byte> i_bytes,
                                   const TextMatcher& i_pattern);

  // The block with no rows.
  static FilteredBlock withoutRows(const FilteredBlock& i_block);

  // Fills o_buffer from i_offset, or fails.
  static std::expected<void, base::Error> readExactly(
      ports::ByteSource& i_source, const uint64_t i_offset,
      const std::span<std::byte> o_buffer);

  /**
   * @brief Reads and parses lines of one block.
   *
   * Lines in the same group of 64 share one read if they are next to each other
   * in i_lines, so pass them in order.
   *
   * @param[in] i_source The file the block came from.
   * @param[in] i_block The block.
   * @param[in] i_lines Line numbers within the block, from 0.
   * @param[in,out] o_filters Says which filters match each row. No other thread
   *                may use it meanwhile.
   *
   * @return One row per line asked for. A line that does not exist or does not
   *         parse is left out. An error if the source cannot be read or has
   *         become shorter.
   */
  static std::expected<std::vector<Row>, base::Error> readRows(
      ports::ByteSource& i_source, const FilteredBlock& i_block,
      const std::span<const uint64_t> i_lines, FilterEvaluator& o_filters);
};

}  // namespace iv::logcat
