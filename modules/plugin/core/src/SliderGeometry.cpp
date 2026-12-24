#include "iv/plugin/core/SliderGeometry.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace iv::plugin {
namespace {

constexpr double EPSILON = 1e-9;
constexpr double MOST = 1e9;
constexpr uint32_t MOST_DECIMALS = 4U;

bool isWhole(const double i_number) { return std::floor(i_number) == i_number; }

// The digits after the point that a number needs, at most MOST_DECIMALS.
uint32_t decimalsOf(const double i_number) {
  double scale = 1.0;
  for (uint32_t digits = 0U; digits < MOST_DECIMALS; ++digits) {
    const double scaled = i_number * scale;
    if (std::abs(scaled - std::round(scaled)) <=
        EPSILON * std::max(1.0, std::abs(scaled))) {
      return digits;
    }
    scale *= 10.0;
  }
  return MOST_DECIMALS;
}

// Removes the error of the sums: the value has the digits of the slider.
double rounded(const Slider& i_slider, const double i_value) {
  const double scale = std::pow(10.0, static_cast<double>(i_slider.decimals));
  const double value = std::round(i_value * scale) / scale;
  return std::clamp(value, i_slider.min, i_slider.max) + 0.0;  // not -0
}

}  // namespace

std::optional<std::string> SliderGeometry::check(const double i_min,
                                                 const double i_max,
                                                 const double i_step) {
  if (!std::isfinite(i_min) || !std::isfinite(i_max) ||
      !std::isfinite(i_step) || std::abs(i_min) > MOST ||
      std::abs(i_max) > MOST || std::abs(i_step) > MOST) {
    return "min, max and step are numbers from -1e9 to 1e9";
  }
  if (!(i_min < i_max)) {
    return "min must be less than max";
  }
  if (!(i_step > 0.0) || i_step > (i_max - i_min) * (1.0 + EPSILON)) {
    return "step must be more than 0, and at most max - min";
  }
  return std::nullopt;
}

Slider SliderGeometry::make(const double i_min, const double i_max,
                            const double i_step) {
  Slider slider;
  slider.min = i_min;
  slider.max = i_max;
  slider.step = i_step;
  slider.whole = isWhole(i_min) && isWhole(i_max) && isWhole(i_step);
  slider.decimals = slider.whole
                        ? 0U
                        : std::max({decimalsOf(i_min), decimalsOf(i_max),
                                    decimalsOf(i_step), 1U});
  slider.value = i_min;
  return slider;
}

double SliderGeometry::snap(const Slider& i_slider, const double i_raw) {
  if (std::isnan(i_raw)) {
    return i_slider.min;
  }
  const double raw = std::clamp(i_raw, i_slider.min, i_slider.max);
  const double last =
      std::floor((i_slider.max - i_slider.min) / i_slider.step + EPSILON);
  const double index =
      std::clamp(std::round((raw - i_slider.min) / i_slider.step), 0.0, last);
  double value = i_slider.min + index * i_slider.step;
  // The last step may be short of max: max is a value too.
  if (std::abs(raw - i_slider.max) < std::abs(raw - value)) {
    value = i_slider.max;
  }
  return rounded(i_slider, value);
}

double SliderGeometry::stepped(const Slider& i_slider, const double i_current,
                               const int32_t i_direction) {
  const double place = (i_current - i_slider.min) / i_slider.step;
  const double index = i_direction > 0 ? std::floor(place + EPSILON) + 1.0
                                       : std::ceil(place - EPSILON) - 1.0;
  return rounded(i_slider, i_slider.min + index * i_slider.step);
}

double SliderGeometry::valueAt(const Slider& i_slider,
                               const double i_fraction) {
  return snap(i_slider, i_slider.min + std::clamp(i_fraction, 0.0, 1.0) *
                                           (i_slider.max - i_slider.min));
}

double SliderGeometry::fractionOf(const Slider& i_slider,
                                  const double i_value) {
  return std::clamp((i_value - i_slider.min) / (i_slider.max - i_slider.min),
                    0.0, 1.0);
}

std::string SliderGeometry::text(const Slider& i_slider, const double i_value) {
  if (i_slider.whole) {
    return std::format("{}", static_cast<int64_t>(std::llround(i_value)));
  }
  return std::format("{:.{}f}", i_value + 0.0, i_slider.decimals);
}

SliderParts SliderGeometry::partsOf(const Rect& i_rect) {
  SliderParts parts;
  parts.value = {i_rect.x, i_rect.y, i_rect.width, SLIDER_VALUE_HEIGHT};
  const float top = i_rect.y + i_rect.height - SLIDER_ROW_HEIGHT;
  parts.less = {i_rect.x, top, SLIDER_ROW_HEIGHT, SLIDER_ROW_HEIGHT};
  parts.more = {i_rect.x + i_rect.width - SLIDER_ROW_HEIGHT, top,
                SLIDER_ROW_HEIGHT, SLIDER_ROW_HEIGHT};
  const float left = parts.less.x + SLIDER_ROW_HEIGHT + SLIDER_GAP;
  const float right = parts.more.x - SLIDER_GAP;
  parts.track = {left, top, std::max(0.0F, right - left), SLIDER_ROW_HEIGHT};
  parts.thumbRadius = SLIDER_THUMB_RADIUS;
  parts.first = parts.track.x + parts.thumbRadius;
  parts.last = std::max(parts.first,
                        parts.track.x + parts.track.width - parts.thumbRadius);
  parts.line = top + SLIDER_ROW_HEIGHT / 2.0F;
  return parts;
}

double SliderGeometry::fractionAtX(const SliderParts& i_parts,
                                   const float i_x) {
  const float span = i_parts.last - i_parts.first;
  if (span <= 0.0F) {
    return 0.0;
  }
  return std::clamp(static_cast<double>((i_x - i_parts.first) / span), 0.0,
                    1.0);
}

float SliderGeometry::thumbX(const SliderParts& i_parts,
                             const double i_fraction) {
  return i_parts.first +
         static_cast<float>(i_fraction) * (i_parts.last - i_parts.first);
}

}  // namespace iv::plugin
