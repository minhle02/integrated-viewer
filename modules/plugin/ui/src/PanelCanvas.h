#pragma once

// Private to the module: the canvas that a Custom area draws in, with Dear
// ImGui.

#include <imgui.h>

#include <string_view>
#include <unordered_map>

#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/Geometry.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

class PanelCanvas final : public CustomCanvas {
 public:
  // i_area is where the area is on the screen. i_held remembers, between
  // frames, which hit areas were held.
  PanelCanvas(ImDrawList& o_list, const ui::Look& i_look, float i_alpha,
              const Rect& i_area, bool i_enabled, bool i_mouseOver,
              std::unordered_map<ImGuiID, bool>& o_held);

  void line(float i_x1, float i_y1, float i_x2, float i_y2,
            const DrawStyle& i_style) override;
  void rect(float i_x, float i_y, float i_width, float i_height,
            const DrawStyle& i_style) override;
  void circle(float i_x, float i_y, float i_radius,
              const DrawStyle& i_style) override;
  void arc(float i_x, float i_y, float i_radius, float i_from, float i_to,
           const DrawStyle& i_style) override;
  void text(float i_x, float i_y, std::string_view i_utf8,
            const DrawStyle& i_style) override;
  void icon(float i_x, float i_y, std::string_view i_glyph,
            const DrawStyle& i_style) override;
  HitResult hit(std::string_view i_id, float i_x, float i_y, float i_width,
                float i_height) override;
  MouseInArea mouse() override;

  // Whether a hit area took a press, and whether the wheel was given out.
  bool pressed() const { return m_pressed; }
  bool wheelUsed() const { return m_wheelUsed; }

 private:
  ImVec2 where(float i_x, float i_y) const;

  ImDrawList& m_list;
  ui::Look m_look;
  float m_alpha;
  Rect m_area;
  bool m_enabled;
  bool m_mouseOver;
  std::unordered_map<ImGuiID, bool>& m_held;
  bool m_pressed = false;
  bool m_wheelUsed = false;
};

}  // namespace iv::plugin
