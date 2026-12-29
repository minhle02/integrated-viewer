#pragma once

// The design tokens and the themes that give them values. Views name a
// purpose, never a color of their own.
//
// In each theme the marks have one lightness, so that no mark stands out more
// than another. ThemeTest checks that text stays readable in every theme.

#include <array>
#include <cstdint>
#include <string_view>

#include "iv/ui/RowStyle.h"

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

// One row of the theme drop-down: one theme in its dark or its light form.
// The order is that of the drop-down: by theme, dark before light.
enum ThemeId : uint8_t {
  THEME_ID_GRAPHITE_DARK = 0,
  THEME_ID_GRAPHITE_LIGHT,
  THEME_ID_DEEP_DARK,
  THEME_ID_DEEP_LIGHT,
  THEME_ID_STUDIO_DARK,
  THEME_ID_STUDIO_LIGHT,
  THEME_ID_STONE_DARK,
  THEME_ID_STONE_LIGHT,
  THEME_ID_SLATE_DARK,
  THEME_ID_SLATE_LIGHT,
  THEME_ID_MAX,
};

// What a theme id gives: the color of each token and each mark, and the size
// of the corners.
struct Palette {
  std::string_view name;   // as the settings keep it, such as "stone-light"
  std::string_view label;  // as the drop-down shows it, such as "Stone Light"
  ThemeMode mode = THEME_MODE_DARK;
  std::array<Color, COLOR_TOKEN_MAX> colors = {};
  std::array<Color, MARK_COLOR_MAX> marks = {};
  float corner = 0.0F;       // of controls
  float popupCorner = 0.0F;  // of popups and dialogs
};

// The values come from the mockup docs/ui-mockup/themes, which also checks
// them as ThemeTest does.
inline constexpr std::array<Palette, THEME_ID_MAX> PALETTES = {{
    // Graphite: neutral greys, toolbars lighter than the log.
    {.name = "graphite-dark",
     .label = "Graphite Dark",
     .mode = THEME_MODE_DARK,
     .colors = {{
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
     }},
     .marks = {{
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
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
    {.name = "graphite-light",
     .label = "Graphite Light",
     .mode = THEME_MODE_LIGHT,
     .colors = {{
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
     }},
     .marks = {{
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
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
    // Deep: toolbars and panels darker than the content, a blue main button.
    {.name = "deep-dark",
     .label = "Deep Dark",
     .mode = THEME_MODE_DARK,
     .colors = {{
         {0x1f, 0x1f, 0x1f},  // table
         {0x18, 0x18, 0x18},  // panel
         {0x18, 0x18, 0x18},  // bar
         {0x2b, 0x2b, 0x2b},  // raised
         {0x2b, 0x2b, 0x2b},  // line
         {0x3c, 0x3c, 0x3c},  // strong
         {0x30, 0x30, 0x30},  // hover
         {0xcc, 0xcc, 0xcc},  // text
         {0xa0, 0xa0, 0xa0},  // dim
         {0x6b, 0x6b, 0x6b},  // faint
         {0x1e, 0x3a, 0x52},  // selected
         {0x37, 0x94, 0xff},  // focus
         {0x0a, 0x6f, 0xc2},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xe2, 0xc0, 0x62},  // hit
         {0x1f, 0x1f, 0x1f},  // hitText
     }},
     .marks = {{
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
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
    {.name = "deep-light",
     .label = "Deep Light",
     .mode = THEME_MODE_LIGHT,
     .colors = {{
         {0xff, 0xff, 0xff},  // table
         {0xf8, 0xf8, 0xf8},  // panel
         {0xf8, 0xf8, 0xf8},  // bar
         {0xff, 0xff, 0xff},  // raised
         {0xe5, 0xe5, 0xe5},  // line
         {0xce, 0xce, 0xce},  // strong
         {0xf0, 0xf0, 0xf0},  // hover
         {0x3b, 0x3b, 0x3b},  // text
         {0x61, 0x61, 0x61},  // dim
         {0xa0, 0xa0, 0xa0},  // faint
         {0xd6, 0xe8, 0xfa},  // selected
         {0x00, 0x5f, 0xb8},  // focus
         {0x00, 0x5f, 0xb8},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xfb, 0xe2, 0x8a},  // hit
         {0x1f, 0x1f, 0x1f},  // hitText
     }},
     .marks = {{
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
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
    // Studio: flat mid-grey surfaces, controls told apart by their fill.
    {.name = "studio-dark",
     .label = "Studio Dark",
     .mode = THEME_MODE_DARK,
     .colors = {{
         {0x1e, 0x1e, 0x1e},  // table
         {0x2c, 0x2c, 0x2c},  // panel
         {0x2c, 0x2c, 0x2c},  // bar
         {0x38, 0x38, 0x38},  // raised
         {0x3a, 0x3a, 0x3a},  // line
         {0x44, 0x44, 0x44},  // strong
         {0x40, 0x40, 0x40},  // hover
         {0xf0, 0xf0, 0xf0},  // text
         {0xb8, 0xb8, 0xb8},  // dim
         {0x7a, 0x7a, 0x7a},  // faint
         {0x1c, 0x3c, 0x5a},  // selected
         {0x0c, 0x8c, 0xe9},  // focus
         {0x0a, 0x6f, 0xc2},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xf5, 0xc8, 0x4c},  // hit
         {0x1e, 0x1e, 0x1e},  // hitText
     }},
     .marks = {{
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
     }},
     .corner = 5.0F,
     .popupCorner = 7.0F},
    {.name = "studio-light",
     .label = "Studio Light",
     .mode = THEME_MODE_LIGHT,
     .colors = {{
         {0xff, 0xff, 0xff},  // table
         {0xff, 0xff, 0xff},  // panel
         {0xff, 0xff, 0xff},  // bar
         {0xf3, 0xf3, 0xf3},  // raised
         {0xe6, 0xe6, 0xe6},  // line
         {0xd6, 0xd6, 0xd6},  // strong
         {0xec, 0xec, 0xec},  // hover
         {0x1e, 0x1e, 0x1e},  // text
         {0x61, 0x61, 0x61},  // dim
         {0xa8, 0xa8, 0xa8},  // faint
         {0xe2, 0xf1, 0xfd},  // selected
         {0x0d, 0x84, 0xde},  // focus
         {0x0a, 0x73, 0xc4},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xff, 0xe2, 0x7a},  // hit
         {0x1e, 0x1e, 0x1e},  // hitText
     }},
     .marks = {{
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
     }},
     .corner = 5.0F,
     .popupCorner = 7.0F},
    // Stone: warm greys, an amber focus.
    {.name = "stone-dark",
     .label = "Stone Dark",
     .mode = THEME_MODE_DARK,
     .colors = {{
         {0x1b, 0x1a, 0x18},  // table
         {0x21, 0x1f, 0x1d},  // panel
         {0x26, 0x24, 0x21},  // bar
         {0x2f, 0x2c, 0x29},  // raised
         {0x35, 0x32, 0x2e},  // line
         {0x4d, 0x49, 0x45},  // strong
         {0x33, 0x30, 0x2c},  // hover
         {0xe6, 0xe1, 0xd9},  // text
         {0xaa, 0xa3, 0x9a},  // dim
         {0x6e, 0x69, 0x62},  // faint
         {0x3b, 0x34, 0x27},  // selected
         {0xc9, 0x9d, 0x5e},  // focus
         {0xe6, 0xe1, 0xd9},  // accent
         {0x1b, 0x1a, 0x18},  // onAccent
         {0xd9, 0xb4, 0x5a},  // hit
         {0x1b, 0x1a, 0x18},  // hitText
     }},
     .marks = {{
         {0xf2, 0xa5, 0x94},  // red
         {0xea, 0xab, 0x7c},  // orange
         {0xd6, 0xb8, 0x6c},  // yellow
         {0xb5, 0xc2, 0x7a},  // olive
         {0x97, 0xc9, 0x93},  // green
         {0x7b, 0xc9, 0xbd},  // teal
         {0x93, 0xbd, 0xe6},  // blue
         {0xc2, 0xb0, 0xe8},  // violet
         {0xe8, 0xa5, 0xbf},  // pink
         {0xc7, 0xa7, 0x85},  // brown
     }},
     .corner = 3.0F,
     .popupCorner = 5.0F},
    {.name = "stone-light",
     .label = "Stone Light",
     .mode = THEME_MODE_LIGHT,
     .colors = {{
         {0xfc, 0xfb, 0xf8},  // table
         {0xf4, 0xf2, 0xee},  // panel
         {0xec, 0xe9, 0xe3},  // bar
         {0xff, 0xff, 0xff},  // raised
         {0xde, 0xda, 0xd2},  // line
         {0xc4, 0xbe, 0xb4},  // strong
         {0xef, 0xec, 0xe6},  // hover
         {0x2a, 0x27, 0x24},  // text
         {0x5f, 0x59, 0x53},  // dim
         {0x9a, 0x94, 0x8b},  // faint
         {0xef, 0xe2, 0xc6},  // selected
         {0x94, 0x66, 0x1f},  // focus
         {0x2f, 0x2c, 0x29},  // accent
         {0xfc, 0xfb, 0xf8},  // onAccent
         {0xf6, 0xd7, 0x7a},  // hit
         {0x2a, 0x27, 0x24},  // hitText
     }},
     .marks = {{
         {0x93, 0x3a, 0x33},  // red
         {0x8a, 0x45, 0x00},  // orange
         {0x6f, 0x57, 0x00},  // yellow
         {0x53, 0x62, 0x00},  // olive
         {0x1f, 0x6a, 0x33},  // green
         {0x08, 0x66, 0x5f},  // teal
         {0x18, 0x5d, 0x92},  // blue
         {0x61, 0x4b, 0x93},  // violet
         {0x89, 0x3b, 0x60},  // pink
         {0x74, 0x52, 0x2f},  // brown
     }},
     .corner = 3.0F,
     .popupCorner = 5.0F},
    // Slate: a small cool tint, panels lighter than the content.
    {.name = "slate-dark",
     .label = "Slate Dark",
     .mode = THEME_MODE_DARK,
     .colors = {{
         {0x1e, 0x1f, 0x22},  // table
         {0x26, 0x28, 0x2b},  // panel
         {0x2b, 0x2d, 0x30},  // bar
         {0x31, 0x33, 0x37},  // raised
         {0x39, 0x3b, 0x40},  // line
         {0x4e, 0x51, 0x57},  // strong
         {0x36, 0x38, 0x3d},  // hover
         {0xdf, 0xe1, 0xe5},  // text
         {0xa2, 0xa5, 0xad},  // dim
         {0x6f, 0x73, 0x7a},  // faint
         {0x25, 0x39, 0x5c},  // selected
         {0x54, 0x8a, 0xf7},  // focus
         {0x2f, 0x66, 0xd6},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xe8, 0xc4, 0x6a},  // hit
         {0x1e, 0x1f, 0x22},  // hitText
     }},
     .marks = {{
         {0xf2, 0xa3, 0x9c},  // red
         {0xea, 0xaa, 0x7f},  // orange
         {0xd2, 0xb8, 0x71},  // yellow
         {0xb2, 0xc4, 0x7e},  // olive
         {0x8e, 0xcc, 0x9a},  // green
         {0x6a, 0xce, 0xc8},  // teal
         {0x8c, 0xc2, 0xf5},  // blue
         {0xc2, 0xb2, 0xf4},  // violet
         {0xea, 0xa2, 0xc3},  // pink
         {0xc2, 0xa5, 0x89},  // brown
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
    {.name = "slate-light",
     .label = "Slate Light",
     .mode = THEME_MODE_LIGHT,
     .colors = {{
         {0xff, 0xff, 0xff},  // table
         {0xf7, 0xf8, 0xfa},  // panel
         {0xf2, 0xf3, 0xf5},  // bar
         {0xff, 0xff, 0xff},  // raised
         {0xeb, 0xec, 0xf0},  // line
         {0xc9, 0xcc, 0xd6},  // strong
         {0xec, 0xee, 0xf2},  // hover
         {0x22, 0x24, 0x28},  // text
         {0x5e, 0x62, 0x70},  // dim
         {0xa8, 0xad, 0xbd},  // faint
         {0xd5, 0xe1, 0xff},  // selected
         {0x2f, 0x66, 0xd6},  // focus
         {0x2f, 0x66, 0xd6},  // accent
         {0xff, 0xff, 0xff},  // onAccent
         {0xfc, 0xe9, 0xa1},  // hit
         {0x22, 0x24, 0x28},  // hitText
     }},
     .marks = {{
         {0x92, 0x3a, 0x37},  // red
         {0x8b, 0x45, 0x01},  // orange
         {0x70, 0x58, 0x00},  // yellow
         {0x53, 0x63, 0x00},  // olive
         {0x14, 0x6d, 0x34},  // green
         {0x05, 0x69, 0x65},  // teal
         {0x0b, 0x5c, 0x99},  // blue
         {0x61, 0x4a, 0x96},  // violet
         {0x8a, 0x3a, 0x64},  // pink
         {0x75, 0x53, 0x31},  // brown
     }},
     .corner = 4.0F,
     .popupCorner = 6.0F},
}};

// Sizes are in logical units, which the display's scale multiplies.
constexpr float SPACING_2 = 2.0F;
constexpr float SPACING_4 = 4.0F;
constexpr float SPACING_8 = 8.0F;
constexpr float SPACING_12 = 12.0F;
constexpr float SPACING_16 = 16.0F;
constexpr float SPACING_24 = 24.0F;

constexpr float ROW_HEIGHT = 20.0F;
// What each line of text after the first adds to the height of a row.
constexpr float ROW_LINE_STEP = 16.0F;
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
