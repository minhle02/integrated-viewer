#include "GrowthFeed.h"

#include <utility>

#include "LiveInput.h"

namespace iv::logcat {

GrowthFeed::GrowthFeed(std::shared_ptr<Looper> i_looper,
                       const uint64_t i_follow)
    : m_looper(std::move(i_looper)), m_follow(i_follow) {}

void GrowthFeed::grew(const ports::FileExtent& i_extent) {
  m_looper->post(LiveInput(FileGrew{m_follow, i_extent}));
}

}  // namespace iv::logcat
