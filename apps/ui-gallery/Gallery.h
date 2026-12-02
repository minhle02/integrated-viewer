#pragma once

#include <cstdint>
#include <string>

namespace iv::gallery {

// What the gallery shows. So far only a check of typing Korean; the UI kit's
// components are added as they are built.
class Gallery {
 public:
  // Draws one frame. Call between Dear ImGui's NewFrame and Render.
  void draw();

 private:
  std::string m_first;
  std::string m_second;
  // The text of the first field at the last Enter, and how many there were.
  std::string m_entered;
  uint32_t m_enterCount = 0U;
};

}  // namespace iv::gallery
