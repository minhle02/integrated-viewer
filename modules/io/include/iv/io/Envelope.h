#pragma once

#include <cstdint>
#include <memory>

namespace iv::io {

class FeatureHostBase;

// What an envelope carries to its feature.
class Delivery {
 public:
  virtual ~Delivery() = default;
  // On the loop's thread, once.
  virtual void deliverTo(FeatureHostBase& o_host) = 0;
};

// What the loop's looper holds: which feature, and what for it.
struct Envelope {
  uint32_t feature = 0U;
  std::unique_ptr<Delivery> delivery;
};

}  // namespace iv::io
