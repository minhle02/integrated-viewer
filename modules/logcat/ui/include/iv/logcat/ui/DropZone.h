#pragma once

#include <filesystem>
#include <vector>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// A place in the window, in its units.
struct DropPoint {
  float x = 0.0F;
  float y = 0.0F;
};

// The part of the window that accepts files and folders from outside.
struct DropZone {
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;

  bool contains(const DropPoint i_point) const {
    return i_point.x >= left && i_point.x < right && i_point.y >= top &&
           i_point.y < bottom;
  }
};

// What the user dropped.
struct DroppedItems {
  std::vector<ports::FileRef> files;
  std::vector<std::filesystem::path> folders;
};

}  // namespace iv::logcat
