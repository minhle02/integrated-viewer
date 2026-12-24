#include "iv/ui/UserColor.h"

#include <array>

namespace iv::ui {
namespace {

constexpr std::array<std::string_view, USER_HUE_MAX> HUE_NAMES = {
    "red", "orange", "yellow", "green", "cyan", "blue", "purple", "magenta"};

// The true shade has no name: its color is named by the hue alone.
constexpr std::array<std::string_view, USER_SHADE_MAX> SHADE_NAMES = {
    "lightest", "lighter", "", "darker", "darkest"};

constexpr std::array<std::string_view, USER_COLOR_STYLE_MAX> STYLE_NAMES = {
    "text", "highlight"};

// In the order of MarkColor.
constexpr std::array<UserColor, MARK_COLOR_MAX> FROM_MARK = {{
    {USER_HUE_RED, USER_SHADE_TRUE},         // red
    {USER_HUE_ORANGE, USER_SHADE_TRUE},      // orange
    {USER_HUE_YELLOW, USER_SHADE_TRUE},      // yellow
    {USER_HUE_YELLOW, USER_SHADE_DARKER},    // olive
    {USER_HUE_GREEN, USER_SHADE_TRUE},       // green
    {USER_HUE_CYAN, USER_SHADE_DARKER},      // teal
    {USER_HUE_BLUE, USER_SHADE_TRUE},        // blue
    {USER_HUE_PURPLE, USER_SHADE_TRUE},      // violet
    {USER_HUE_MAGENTA, USER_SHADE_LIGHTER},  // pink
    {USER_HUE_ORANGE, USER_SHADE_DARKEST},   // brown
}};

std::optional<UserHue> hueOf(const std::string_view i_name) {
  for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
    if (HUE_NAMES[hue] == i_name) {
      return static_cast<UserHue>(hue);
    }
  }
  return std::nullopt;
}

std::optional<UserShade> shadeOf(const std::string_view i_name) {
  for (uint8_t shade = 0U; shade < USER_SHADE_MAX; ++shade) {
    if (shade != USER_SHADE_TRUE && SHADE_NAMES[shade] == i_name) {
      return static_cast<UserShade>(shade);
    }
  }
  return std::nullopt;
}

}  // namespace

std::string UserColors::name(const UserColor i_color) {
  std::string text(HUE_NAMES[i_color.hue]);
  if (i_color.shade != USER_SHADE_TRUE) {
    text += '-';
    text += SHADE_NAMES[i_color.shade];
  }
  return text;
}

std::optional<UserColor> UserColors::find(const std::string_view i_name) {
  const size_t dash = i_name.find('-');
  const std::optional<UserHue> hue = hueOf(i_name.substr(0U, dash));
  if (!hue) {
    return std::nullopt;
  }
  if (dash == std::string_view::npos) {
    return UserColor{*hue, USER_SHADE_TRUE};
  }
  const std::optional<UserShade> shade = shadeOf(i_name.substr(dash + 1U));
  if (!shade) {
    return std::nullopt;
  }
  return UserColor{*hue, *shade};
}

std::string_view UserColors::styleName(const UserColorStyle i_style) {
  return STYLE_NAMES[i_style];
}

std::optional<UserColorStyle> UserColors::findStyle(
    const std::string_view i_name) {
  for (uint8_t style = 0U; style < USER_COLOR_STYLE_MAX; ++style) {
    if (STYLE_NAMES[style] == i_name) {
      return static_cast<UserColorStyle>(style);
    }
  }
  return std::nullopt;
}

UserColor UserColors::fromMark(const MarkColor i_mark) {
  return FROM_MARK[i_mark];
}

}  // namespace iv::ui
