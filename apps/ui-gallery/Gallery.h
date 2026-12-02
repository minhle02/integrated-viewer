#pragma once

#include <cstdint>
#include <string>

#include "iv/ui/Fonts.h"
#include "iv/ui/Tokens.h"

namespace iv::gallery {

// Which theme the gallery shows. SYSTEM follows the system's mode.
enum ThemeChoice : uint8_t {
  THEME_CHOICE_SYSTEM = 0,
  THEME_CHOICE_DARK,
  THEME_CHOICE_LIGHT,
  THEME_CHOICE_MAX,
};

// What the gallery shows: the design tokens, fonts and icons, and a check of
// typing Korean. The UI kit's components are added as they are built.
class Gallery {
 public:
  Gallery(const ui::FontSet& i_fonts, const ThemeChoice i_choice)
      : m_fonts(i_fonts), m_choice(i_choice) {}

  // Draws one frame. Call between Dear ImGui's NewFrame and Render.
  void draw(const bool i_systemPrefersDark);

 private:
  void drawBaseColors(const ui::ThemeMode i_mode) const;
  void drawMarks(const ui::ThemeMode i_mode) const;
  void drawFonts() const;
  void drawSizes(const ui::ThemeMode i_mode) const;
  void drawInput();
  void heading(const char* const i_text) const;

  ui::FontSet m_fonts;
  ThemeChoice m_choice;
  std::string m_first;
  std::string m_second;
  // The text of the first field at the last Enter, and how many there were.
  std::string m_entered;
  uint32_t m_enterCount = 0U;
};

}  // namespace iv::gallery
