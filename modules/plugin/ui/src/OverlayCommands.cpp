#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/plugin/ui/OverlayPainter.h"

namespace iv::plugin {
namespace {

// A color that is not there.
constexpr double NO_COLOR = -1.0;

double code(const OverlayCommand i_command) {
  return static_cast<double>(i_command);
}

}  // namespace

void OverlayCommands::begin(const Rect& i_picture) {
  m_origin = {i_picture.x, i_picture.y};
  m_numbers.clear();
  m_texts.clear();
  m_numbers.push_back(i_picture.width);
  m_numbers.push_back(i_picture.height);
}

const std::vector<double>& OverlayCommands::numbers() const {
  return m_numbers;
}

const std::vector<std::string>& OverlayCommands::texts() const {
  return m_texts;
}

bool OverlayCommands::operator==(const OverlayCommands& i_other) const {
  return m_numbers == i_other.m_numbers && m_texts == i_other.m_texts;
}

void OverlayCommands::clip(const Rect& /*i_rect*/) {}

void OverlayCommands::unclip() {}

void OverlayCommands::line(const Point& i_from, const Point& i_to,
                           const uint32_t i_color, const float i_width) {
  m_numbers.push_back(code(OVERLAY_COMMAND_LINE));
  point(i_from);
  point(i_to);
  color(i_color);
  m_numbers.push_back(i_width);
}

void OverlayCommands::rect(const Point& i_low, const Point& i_high,
                           const ShapePaint& i_paint) {
  m_numbers.push_back(code(OVERLAY_COMMAND_RECT));
  point(i_low);
  m_numbers.push_back(i_high.x - i_low.x);
  m_numbers.push_back(i_high.y - i_low.y);
  color(i_paint.fill);
  color(i_paint.stroke);
  m_numbers.push_back(i_paint.width);
  m_numbers.push_back(i_paint.radius);
}

void OverlayCommands::circle(const Point& i_center, const float i_radius,
                             const ShapePaint& i_paint) {
  m_numbers.push_back(code(OVERLAY_COMMAND_CIRCLE));
  point(i_center);
  m_numbers.push_back(i_radius);
  color(i_paint.fill);
  color(i_paint.stroke);
  m_numbers.push_back(i_paint.width);
}

void OverlayCommands::text(const Point& i_at, const OverlayFont& i_font,
                           const uint32_t i_color,
                           const std::string_view i_text) {
  m_numbers.push_back(code(OVERLAY_COMMAND_TEXT));
  point(i_at);
  m_numbers.push_back(i_font.ref.size);
  m_numbers.push_back(i_font.strong ? 1.0 : 0.0);
  color(i_color);
  textIndex(i_text);
}

void OverlayCommands::tag(const Point& i_corner, const TagStyle& i_style,
                          const std::string_view i_text) {
  m_numbers.push_back(code(OVERLAY_COMMAND_TAG));
  point(i_corner);
  m_numbers.push_back(i_style.height);
  m_numbers.push_back(i_style.padding);
  m_numbers.push_back(i_style.radius);
  m_numbers.push_back(i_style.font.ref.size);
  m_numbers.push_back(i_style.font.strong ? 1.0 : 0.0);
  color(i_style.fill);
  color(i_style.frame);
  color(i_style.text);
  textIndex(i_text);
}

void OverlayCommands::point(const Point& i_point) {
  m_numbers.push_back(i_point.x - m_origin.x);
  m_numbers.push_back(i_point.y - m_origin.y);
}

void OverlayCommands::color(const std::optional<uint32_t>& i_color) {
  m_numbers.push_back(i_color ? static_cast<double>(*i_color) : NO_COLOR);
}

void OverlayCommands::textIndex(const std::string_view i_text) {
  m_numbers.push_back(static_cast<double>(m_texts.size()));
  m_texts.emplace_back(i_text);
}

}  // namespace iv::plugin
