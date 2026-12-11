#include "iv/logcat/app/volumes/Volumes.h"

#include <cassert>
#include <utility>

namespace iv::logcat {

void Volumes::add(VolumeSpec i_spec, VolumeOps i_ops) {
  assert(i_ops.list);
  assert((i_spec.save != SAVE_KIND_NONE) == static_cast<bool>(i_ops.save));
  assert(!m_ops.at(i_spec.id).list);
  i_spec.deletesFiles = static_cast<bool>(i_ops.removeFiles);
  i_spec.deletesCaches = static_cast<bool>(i_ops.removeCaches);
  m_ops.at(i_spec.id) = std::move(i_ops);
  m_specs.push_back(std::move(i_spec));
}

}  // namespace iv::logcat
