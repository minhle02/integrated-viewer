#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "FilteredBlock.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/ports/ByteSource.h"

namespace iv::logcat {

// How one layer treats the lines of one block.
struct LayerRule {
  // False if the block is after the layer's limit: every line fails.
  bool covers = true;
  bool isEmpty = true;  // the layer lets every line through
  // For a layer that is not empty: the compiled filters, which must be set
  // before lines are checked. They belong to a ReadBuffer.
  FilterEvaluator* evaluator = nullptr;
};
using LayerRules = std::array<LayerRule, LAYER_MAX>;

// The work on one block. It keeps nothing between calls, so any thread may use
// it.
class BlockProcessor {
 public:
  // The block with its lines indexed, and no bits yet. i_bytes must hold whole
  // lines, as BlockReader returns them.
  static LayeredBlock index(const BlockPosition& i_position,
                            const std::span<const std::byte> i_bytes);

  // What each layer does with the block of this number, from 0 in its load.
  // Evaluators are not set.
  static LayerRules rulesOf(const LayerSet& i_layers, const uint64_t i_block);

  // Compiles the filters of the layers from i_from up into o_buffer, unless it
  // has them already, and sets the evaluators of o_rules. A failure names the
  // filter.
  static std::expected<void, FilterError> compile(const LayerSet& i_layers,
                                                  const Layer i_from,
                                                  ReadBuffer& o_buffer,
                                                  LayerRules& o_rules);

  // Whether the lines of the block must be read to evaluate the layers from
  // i_from up. They need not be if no line passes the layer below, or if the
  // layers are empty or do not cover the block: what they let through is
  // known.
  static bool needsBytes(const LayeredBlock& i_block, const Layer i_from,
                         const LayerRules& i_rules);

  /**
   * @brief Evaluates the layers from one up.
   *
   * Each layer is evaluated only on the lines that passed the one below. A line
   * that is not logcat has only a message, so only conditions on the message or
   * the whole line can match it. An empty layer shares the bits below it, and a
   * layer that does not cover the block has none set.
   *
   * @param[in] i_block The block, with its bits for the layers below i_from.
   * @param[in] i_bytes The bytes of the block. They may be empty if
   *            needsBytes is false.
   * @param[in] i_from The lowest layer to evaluate.
   * @param[in] i_rules Those of the block, with their evaluators set.
   * @param[in] i_versions The versions of the layers, to record in the result.
   *
   * @return The block with new bits for the layers from i_from up.
   */
  static LayeredBlock evaluate(
      const LayeredBlock& i_block, const std::span<const std::byte> i_bytes,
      const Layer i_from, const LayerRules& i_rules,
      const std::array<uint64_t, LAYER_MAX>& i_versions);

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
   *
   * @return One row per line asked for. A line that does not exist is left
   *         out; one that is not logcat is a row with only a message. An error
   *         if the source cannot be read or has become shorter.
   */
  static std::expected<std::vector<Row>, base::Error> readRows(
      ports::ByteSource& i_source, const FilteredBlock& i_block,
      const std::span<const uint64_t> i_lines);
};

}  // namespace iv::logcat
