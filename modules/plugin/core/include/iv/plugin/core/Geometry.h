#pragma once

namespace iv::plugin {

struct Point {
  float x = 0.0F;
  float y = 0.0F;
};

struct Rect {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;

  bool contains(const Point& i_point) const {
    return i_point.x >= x && i_point.x < x + width && i_point.y >= y &&
           i_point.y < y + height;
  }
};

}  // namespace iv::plugin
