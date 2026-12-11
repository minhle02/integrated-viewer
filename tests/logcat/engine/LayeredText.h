#pragma once

// Blocks of text made as the engine makes them, for tests.

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "BlockProcessor.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"

namespace iv::logcat {

// A block of text with every layer evaluated, as a parse task does. i_number is
// its position in the load, which the layers' limits count.
inline LayeredBlock layeredBlockOf(const BlockPosition& i_position,
                                   const std::string_view i_text,
                                   const LayerSet& i_layers = {},
                                   const uint64_t i_number = 0U) {
  const auto bytes = std::as_bytes(std::span(i_text));
  ReadBuffer buffer;
  LayerRules rules = BlockProcessor::rulesOf(i_layers, i_number, nullptr);
  REQUIRE(BlockProcessor::compile(i_layers, LAYER_FILTERS, buffer, rules)
              .has_value());
  return BlockProcessor::evaluate(BlockProcessor::index(i_position, bytes),
                                  bytes, LAYER_FILTERS, rules,
                                  i_layers.versions);
}

// What the log panel keeps of a block of text that the filters of the list
// let through: the lines that parse, if there are none.
inline FilteredBlock filteredBlockOf(const BlockPosition& i_position,
                                     const std::string_view i_text,
                                     const std::vector<Filter>& i_list = {}) {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = i_list;
  return LayeredBlocks::filtered(layeredBlockOf(i_position, i_text, layers),
                                 LAYER_QUICK);
}

}  // namespace iv::logcat
