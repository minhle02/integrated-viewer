#pragma once

// The design tokens, in the Graphite look: plain neutral greys, and color only
// where it means something. Views name a purpose, never a color of their own.
//
// The values come from one lightness for all marks in a theme, so that no mark
// stands out more than another. ThemeTest checks that text stays readable.

#include <array>
#include <cstdint>

namespace iv::ui {

struct Color {
  uint8_t red = 0U;
  uint8_t green = 0U;
  uint8_t blue = 0U;
};

enum ThemeMode : uint8_t {
  THEME_MODE_DARK = 0,
  THEME_MODE_LIGHT,
  THEME_MODE_MAX,
};

// What a color is for.
//
//   TABLE      behind the log, and behind text fields
//   PANEL      behind side panels
//   BAR        toolbars, headers and the status bar
//   RAISED     buttons, dialogs and popups
//   LINE       dividers, and rows not yet received
//   STRONG     borders of controls, and splitters
//   HOVER      under the mouse
//   TEXT       ordinary text
//   DIM        secondary text, such as headers and less important rows
//   FAINT      disabled things only: it is not readable enough for the rest
//   SELECTED   behind what is selected
//   FOCUS      around the field that has the keyboard
//   ACCENT     the main button, and progress
//   ON_ACCENT  text on ACCENT
//   HIT        behind text found by a search
//   HIT_TEXT   text on HIT
enum ColorToken : uint8_t {
  COLOR_TOKEN_TABLE = 0,
  COLOR_TOKEN_PANEL,
  COLOR_TOKEN_BAR,
  COLOR_TOKEN_RAISED,
  COLOR_TOKEN_LINE,
  COLOR_TOKEN_STRONG,
  COLOR_TOKEN_HOVER,
  COLOR_TOKEN_TEXT,
  COLOR_TOKEN_DIM,
  COLOR_TOKEN_FAINT,
  COLOR_TOKEN_SELECTED,
  COLOR_TOKEN_FOCUS,
  COLOR_TOKEN_ACCENT,
  COLOR_TOKEN_ON_ACCENT,
  COLOR_TOKEN_HIT,
  COLOR_TOKEN_HIT_TEXT,
  COLOR_TOKEN_MAX,
};

// The colors a filter can give its rows. Errors are RED, warnings YELLOW and
// success GREEN.
enum MarkColor : uint8_t {
  MARK_COLOR_RED = 0,
  MARK_COLOR_ORANGE,
  MARK_COLOR_YELLOW,
  MARK_COLOR_OLIVE,
  MARK_COLOR_GREEN,
  MARK_COLOR_TEAL,
  MARK_COLOR_BLUE,
  MARK_COLOR_VIOLET,
  MARK_COLOR_PINK,
  MARK_COLOR_BROWN,
  MARK_COLOR_MAX,
};

inline constexpr auto DARK_COLORS = std::to_array<Color>({
    {0x18, 0x18, 0x18},  // table
    {0x1f, 0x1f, 0x1f},  // panel
    {0x25, 0x25, 0x25},  // bar
    {0x2c, 0x2c, 0x2c},  // raised
    {0x34, 0x34, 0x34},  // line
    {0x4d, 0x4d, 0x4d},  // strong
    {0x2a, 0x2a, 0x2a},  // hover
    {0xdb, 0xdb, 0xdb},  // text
    {0xa1, 0xa1, 0xa1},  // dim
    {0x69, 0x69, 0x69},  // faint
    {0x25, 0x36, 0x45},  // selected
    {0x74, 0xa4, 0xcd},  // focus
    {0xd4, 0xd4, 0xd4},  // accent
    {0x18, 0x18, 0x18},  // onAccent
    {0xe5, 0xc0, 0x57},  // hit
    {0x18, 0x18, 0x18},  // hitText
});
static_assert(DARK_COLORS.size() == COLOR_TOKEN_MAX);

inline constexpr auto LIGHT_COLORS = std::to_array<Color>({
    {0xfd, 0xfd, 0xfd},  // table
    {0xf3, 0xf3, 0xf3},  // panel
    {0xea, 0xea, 0xea},  // bar
    {0xff, 0xff, 0xff},  // raised
    {0xdc, 0xdc, 0xdc},  // line
    {0xbe, 0xbe, 0xbe},  // strong
    {0xed, 0xed, 0xed},  // hover
    {0x24, 0x24, 0x24},  // text
    {0x5d, 0x5d, 0x5d},  // dim
    {0x92, 0x92, 0x92},  // faint
    {0xd0, 0xe6, 0xf9},  // selected
    {0x3c, 0x7a, 0xab},  // focus
    {0x2e, 0x2e, 0x2e},  // accent
    {0xfc, 0xfc, 0xfc},  // onAccent
    {0xfb, 0xdd, 0x67},  // hit
    {0x1f, 0x1f, 0x1f},  // hitText
});
static_assert(LIGHT_COLORS.size() == COLOR_TOKEN_MAX);

inline constexpr auto DARK_MARKS = std::to_array<Color>({
    {0xf2, 0xa3, 0x9c},  // red
    {0xea, 0xaa, 0x7f},  // orange
    {0xd2, 0xb8, 0x71},  // yellow
    {0xb2, 0xc4, 0x7e},  // olive
    {0x8e, 0xcc, 0x9a},  // green
    {0x6a, 0xce, 0xc8},  // teal
    {0x86, 0xc1, 0xf4},  // blue
    {0xbf, 0xaf, 0xf2},  // violet
    {0xea, 0xa2, 0xc3},  // pink
    {0xc2, 0xa5, 0x89},  // brown
});
static_assert(DARK_MARKS.size() == MARK_COLOR_MAX);

inline constexpr auto LIGHT_MARKS = std::to_array<Color>({
    {0x92, 0x3a, 0x37},  // red
    {0x8b, 0x45, 0x01},  // orange
    {0x70, 0x58, 0x00},  // yellow
    {0x53, 0x63, 0x00},  // olive
    {0x14, 0x6d, 0x34},  // green
    {0x05, 0x69, 0x65},  // teal
    {0x01, 0x5f, 0x98},  // blue
    {0x61, 0x4a, 0x96},  // violet
    {0x8a, 0x3a, 0x64},  // pink
    {0x75, 0x53, 0x31},  // brown
});
static_assert(LIGHT_MARKS.size() == MARK_COLOR_MAX);

// Sizes are in logical units, which the display's scale multiplies.
constexpr float SPACING_2 = 2.0F;
constexpr float SPACING_4 = 4.0F;
constexpr float SPACING_8 = 8.0F;
constexpr float SPACING_12 = 12.0F;
constexpr float SPACING_16 = 16.0F;
constexpr float SPACING_24 = 24.0F;
constexpr float CORNER_RADIUS = 2.0F;

constexpr float ROW_HEIGHT = 20.0F;
constexpr float CONTROL_HEIGHT = 24.0F;
constexpr float STATUS_BAR_HEIGHT = 22.0F;
constexpr float TOOLBAR_HEIGHT = 40.0F;
// Between the rows of a toolbar of more than one.
constexpr float TOOLBAR_ROW_GAP = 4.0F;
// From the top of a row to the top of the next.
constexpr float TOOLBAR_ROW_STEP = CONTROL_HEIGHT + TOOLBAR_ROW_GAP;
constexpr float TABLE_HEADER_HEIGHT = 24.0F;
constexpr float SCROLLBAR_WIDTH = 12.0F;
// A scrollbar's thumb is never shorter, so that it can still be grabbed.
constexpr float SCROLLBAR_MIN_THUMB = 24.0F;
// The bar drawn where a row has not arrived.
constexpr float PLACEHOLDER_HEIGHT = 8.0F;

// Font sizes as a web page means them: the height of the letters' em square.
constexpr float FONT_SIZE_TEXT = 13.0F;
constexpr float FONT_SIZE_HEADER = 11.0F;
constexpr float FONT_SIZE_LOG = 12.0F;
constexpr float ICON_SIZE = 14.0F;

}  // namespace iv::ui
