#include "LayerSet.h"

#include <utility>

namespace iv::logcat {

std::shared_ptr<const LayerSet> LayerSets::with(
    const LayerSet& i_layers, const Layer i_layer,
    std::vector<Filter> i_filters, const std::optional<uint64_t> i_limit) {
  auto layers = std::make_shared<LayerSet>(i_layers);
  layers->filters[i_layer] = std::move(i_filters);
  ++layers->versions[i_layer];
  layers->limits[i_layer] = i_limit;
  return layers;
}

std::shared_ptr<const LayerSet> LayerSets::forNewLoad(
    const LayerSet& i_layers) {
  auto layers = std::make_shared<LayerSet>(i_layers);
  layers->filters[LAYER_TIME].clear();
  layers->filters[LAYER_SEARCH].clear();
  layers->limits = {};
  return layers;
}

Layer LayerSets::lowestChanged(const LayerSet& i_before,
                               const LayerSet& i_after) {
  for (uint8_t layer = 0U; layer < LAYER_MAX; ++layer) {
    if (i_before.versions[layer] != i_after.versions[layer]) {
      return static_cast<Layer>(layer);
    }
  }
  return LAYER_MAX;
}

bool LayerSets::covers(const LayerSet& i_layers, const Layer i_layer,
                       const uint64_t i_block) {
  const std::optional<uint64_t>& limit = i_layers.limits[i_layer];
  return !limit || i_block < *limit;
}

}  // namespace iv::logcat
