#include "PanelCanvas.h"

#include <imgui_internal.h>

#include <string>

#include "ButtonFlags.h"
#include "PanelPaint.h"

namespace iv::plugin {
namespace {

constexpr float TITLE_TEXT_SIZE = 18.0F;
constexpr float ICON_SIZE_SMALL = 12.0F;
constexpr float ICON_SIZE_NORMAL = 14.0F;
constexpr float ICON_SIZE_TITLE = 20.0F;
constexpr int32_t ARC_SEGMENTS = 24;

}  // namespace

PanelCanvas::PanelCanvas(ImDrawList& o_list, const ui::Look& i_look,
                         const float i_alpha, const Rect& i_area,
                         const bool i_enabled, const bool i_mouseOver,
                         std::unordered_map<ImGuiID, bool>& o_held)
    : m_list(o_list),
      m_look(i_look),
      m_alpha(i_alpha),
      m_area(i_area),
      m_enabled(i_enabled),
      m_mouseOver(i_mouseOver),
      m_held(o_held) {}

ImVec2 PanelCanvas::where(const float i_x, const float i_y) const {
  return {m_area.x + i_x, m_area.y + i_y};
}

void PanelCanvas::line(const float i_x1, const float i_y1, const float i_x2,
                       const float i_y2, const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  m_list.AddLine(
      where(i_x1, i_y1), where(i_x2, i_y2),
      PanelPaint::paint(context, i_style.stroke.value_or(PAINT_COLOR_TEXT)),
      i_style.width);
}

void PanelCanvas::rect(const float i_x, const float i_y, const float i_width,
                       const float i_height, const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  const ImVec2 first = where(i_x, i_y);
  const ImVec2 second(first.x + i_width, first.y + i_height);
  if (i_style.fill) {
    m_list.AddRectFilled(first, second,
                         PanelPaint::paint(context, *i_style.fill),
                         i_style.radius);
  }
  if (i_style.stroke || !i_style.fill) {
    m_list.AddRect(
        first, second,
        PanelPaint::paint(context, i_style.stroke.value_or(PAINT_COLOR_TEXT)),
        i_style.radius, i_style.width);
  }
}

void PanelCanvas::circle(const float i_x, const float i_y, const float i_radius,
                         const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  const ImVec2 center = where(i_x, i_y);
  if (i_style.fill) {
    m_list.AddCircleFilled(center, i_radius,
                           PanelPaint::paint(context, *i_style.fill));
  }
  if (i_style.stroke || !i_style.fill) {
    m_list.AddCircle(
        center, i_radius,
        PanelPaint::paint(context, i_style.stroke.value_or(PAINT_COLOR_TEXT)),
        0, i_style.width);
  }
}

void PanelCanvas::arc(const float i_x, const float i_y, const float i_radius,
                      const float i_from, const float i_to,
                      const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  m_list.PathArcTo(where(i_x, i_y), i_radius, i_from, i_to, ARC_SEGMENTS);
  m_list.PathStroke(
      PanelPaint::paint(context, i_style.stroke.value_or(PAINT_COLOR_TEXT)),
      i_style.width);
}

void PanelCanvas::text(const float i_x, const float i_y,
                       const std::string_view i_utf8,
                       const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  ui::FontRef font = m_look.fonts.text;
  if (i_style.size == TEXT_SIZE_SMALL) {
    font = m_look.fonts.header;
  } else if (i_style.size == TEXT_SIZE_TITLE) {
    font.size = TITLE_TEXT_SIZE;
  }
  const std::string text(i_utf8);
  m_list.AddText(
      font.font, font.size, where(i_x, i_y),
      PanelPaint::paint(context, i_style.fill.value_or(PAINT_COLOR_TEXT)),
      text.c_str());
}

void PanelCanvas::icon(const float i_x, const float i_y,
                       const std::string_view i_glyph,
                       const DrawStyle& i_style) {
  const PaintContext context{&m_list, m_look, m_alpha};
  float size = ICON_SIZE_NORMAL;
  if (i_style.size == TEXT_SIZE_SMALL) {
    size = ICON_SIZE_SMALL;
  } else if (i_style.size == TEXT_SIZE_TITLE) {
    size = ICON_SIZE_TITLE;
  }
  const std::string glyph(i_glyph);
  m_list.AddText(
      m_look.fonts.text.font, size, where(i_x, i_y),
      PanelPaint::paint(context, i_style.fill.value_or(PAINT_COLOR_TEXT)),
      glyph.c_str());
}

HitResult PanelCanvas::hit(const std::string_view i_id, const float i_x,
                           const float i_y, const float i_width,
                           const float i_height) {
  HitResult result;
  if (!m_enabled) {
    return result;
  }
  const std::string name(i_id);
  const ImGuiID id = ImGui::GetID(name.c_str());
  const ImVec2 first = where(i_x, i_y);
  const ImRect box(first, ImVec2(first.x + i_width, first.y + i_height));
  if (!ImGui::ItemAdd(box, id)) {
    m_held[id] = false;
    return result;
  }
  bool hovered = false;
  bool held = false;
  result.pressed =
      ImGui::ButtonBehavior(box, id, &hovered, &held,
                            ButtonFlags::of({ImGuiButtonFlags_PressedOnClick,
                                             ImGuiButtonFlags_AllowOverlap}));
  result.hovered = hovered;
  result.held = held;
  const bool wasHeld = m_held[id];
  result.released = wasHeld && !held;
  m_held[id] = held;
  m_pressed = m_pressed || result.pressed;
  return result;
}

MouseInArea PanelCanvas::mouse() {
  const ImGuiIO& io = ImGui::GetIO();
  MouseInArea result;
  result.x = io.MousePos.x - m_area.x;
  result.y = io.MousePos.y - m_area.y;
  if (m_enabled && m_mouseOver) {
    // Down is positive, as it is for a steps of a ring.
    result.wheel = -io.MouseWheel;
    m_wheelUsed = m_wheelUsed || io.MouseWheel != 0.0F;
  }
  return result;
}

}  // namespace iv::plugin
