#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// The filters of every layer, with what tells whether a block was checked with
// them. It never changes: a change makes a new one, which tasks share.
struct LayerSet {
  std::array<std::vector<Filter>, LAYER_MAX> filters;
  // One for each layer, which a change of it makes higher. A block is current
  // for a layer if its versions of that layer and of those below are these.
  std::array<uint64_t, LAYER_MAX> versions{};
  // The number of blocks a layer covers, counting from the first of the load.
  // Lines of the blocks after them fail the layer, and are never evaluated.
  // Nothing: it covers every block. Always nothing for an empty layer, which
  // lets every line through.
  std::array<std::optional<uint64_t>, LAYER_MAX> limits;
};

class LayerSets {
 public:
  // The set with i_layer replaced, and its version higher.
  static std::shared_ptr<const LayerSet> with(
      const LayerSet& i_layers, const Layer i_layer,
      std::vector<Filter> i_filters, const std::optional<uint64_t> i_limit);

  // The set a new load starts from: the search is gone and no layer has a
  // limit, as the blocks of the earlier load are.
  static std::shared_ptr<const LayerSet> forNewLoad(const LayerSet& i_layers);

  // The lowest layer whose version differs, or LAYER_MAX if none does.
  static Layer lowestChanged(const LayerSet& i_before, const LayerSet& i_after);

  // Whether the block of this number, counting from 0, is covered by the layer.
  static bool covers(const LayerSet& i_layers, const Layer i_layer,
                     const uint64_t i_block);
};

}  // namespace iv::logcat
