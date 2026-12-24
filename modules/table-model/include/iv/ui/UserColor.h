#pragma once

// The colors that the user gives to their own things, such as a filter or a
// group of quick commands. They are data only: a hue and a shade. The RGB
// values are in UserPalette, and no theme changes them.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "iv/ui/MarkColor.h"

namespace iv::ui {

// The families of color, in the order of the picker.
enum UserHue : uint8_t {
  USER_HUE_RED = 0,
  USER_HUE_ORANGE,
  USER_HUE_YELLOW,
  USER_HUE_GREEN,
  USER_HUE_CYAN,
  USER_HUE_BLUE,
  USER_HUE_PURPLE,
  USER_HUE_MAGENTA,
  USER_HUE_MAX,
};

// The forms of a hue, from light to dark. USER_SHADE_TRUE is the true color.
enum UserShade : uint8_t {
  USER_SHADE_LIGHTEST = 0,
  USER_SHADE_LIGHTER,
  USER_SHADE_TRUE,
  USER_SHADE_DARKER,
  USER_SHADE_DARKEST,
  USER_SHADE_MAX,
};

// All the user colors: each hue in each shade.
inline constexpr size_t USER_COLOR_COUNT =
    static_cast<size_t>(USER_SHADE_MAX) * USER_HUE_MAX;

// How a filter shows its color: the text in the color, or the color behind
// the text.
enum UserColorStyle : uint8_t {
  USER_COLOR_STYLE_TEXT = 0,
  USER_COLOR_STYLE_HIGHLIGHT,
  USER_COLOR_STYLE_MAX,
};

struct UserColor {
  UserHue hue = USER_HUE_BLUE;
  UserShade shade = USER_SHADE_TRUE;
  bool operator==(const UserColor&) const = default;
};

// What a filter gives its lines: a color and a style.
struct UserLook {
  UserColor color;
  UserColorStyle style = USER_COLOR_STYLE_TEXT;
  bool operator==(const UserLook&) const = default;
};

// The names of the user colors, as the settings keep them.
class UserColors {
 public:
  // "blue" for a true color, else the shade after a dash: "blue-lighter".
  static std::string name(const UserColor i_color);
  // The reverse of name(). Empty for any other text.
  static std::optional<UserColor> find(const std::string_view i_name);
  // "text" or "highlight".
  static std::string_view styleName(const UserColorStyle i_style);
  // The reverse of styleName(). Empty for any other text.
  static std::optional<UserColorStyle> findStyle(const std::string_view i_name);
  // The user color that takes the place of an old mark, which filters and
  // groups kept before the user colors.
  static UserColor fromMark(const MarkColor i_mark);
};

}  // namespace iv::ui
