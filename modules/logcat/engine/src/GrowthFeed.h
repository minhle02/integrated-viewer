#pragma once

#include <cstdint>
#include <memory>

#include "Looper.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// Brings the growth of a file that is followed to a session's looper.
class GrowthFeed final : public ports::GrowthListener {
 public:
  // i_follow is the number of this follow, which each message repeats.
  GrowthFeed(std::shared_ptr<Looper> i_looper, const uint64_t i_follow);

  void grew(const ports::FileExtent& i_extent) override;

 private:
  std::shared_ptr<Looper> m_looper;
  uint64_t m_follow;
};

}  // namespace iv::logcat
