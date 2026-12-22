#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "ComponentsPage.h"
#include "DemoRows.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Look.h"
#include "iv/ui/TableTypes.h"
#include "iv/ui/Tokens.h"
#include "iv/ui/VirtualTable.h"

namespace iv::gallery {

// Which theme the gallery shows. SYSTEM follows the system's mode.
enum ThemeChoice : uint8_t {
  THEME_CHOICE_SYSTEM = 0,
  THEME_CHOICE_DARK,
  THEME_CHOICE_LIGHT,
  THEME_CHOICE_MAX,
};

enum GalleryPage : uint8_t {
  GALLERY_PAGE_TOKENS = 0,
  GALLERY_PAGE_TABLE,
  GALLERY_PAGE_COMPONENTS,
  GALLERY_PAGE_MAX,
};

// What the gallery shows. One page has the design tokens, fonts and icons, and
// a check of typing Korean; one the table; and one the other components.
class Gallery {
 public:
  Gallery(const ui::FontSet& i_fonts, const ThemeChoice i_choice,
          const GalleryPage i_page);

  // Opens the components page's dialog, for a picture of it.
  void openDialog() { m_components.openDialog(); }
  // The same for its right-click menu.
  void openMenu() { m_components.openMenu(); }

  // Whether something goes on by itself, so that frames are needed without
  // input.
  bool animating() const;

  // Draws one frame. Call between Dear ImGui's NewFrame and Render.
  void draw(const bool i_systemPrefersDark);

 private:
  void drawBaseColors(const ui::ThemeMode i_mode) const;
  void drawMarks(const ui::ThemeMode i_mode) const;
  void drawFonts() const;
  void drawSizes(const ui::ThemeMode i_mode) const;
  void drawInput();
  void drawSwitches(const ui::Look& i_look);
  void drawTable(const ui::ThemeMode i_mode);
  void drawTableControls(const ui::Look& i_look);
  void copyRows(std::span<const ui::RowRange> i_rows);
  void heading(const char* const i_text) const;

  ui::FontSet m_fonts;
  ThemeChoice m_choice;
  GalleryPage m_page;
  ComponentsPage m_components;
  DemoRows m_rows;
  std::array<ui::TableColumn, 7> m_columns;
  std::optional<ui::TableSelection> m_selection;
  std::optional<uint64_t> m_jump;
  std::string m_goTo;
  bool m_highlight = true;
  // What the last copy did.
  std::string m_note;
  ui::ScrollState m_scroll;
  ui::TableMemory m_tableMemory;
  ui::RowRange m_visible;
  bool m_tableAnimating = false;
  bool m_delay = false;
  bool m_grow = false;
  std::string m_first;
  std::string m_second;
  // The text of the first field at the last Enter, and how many there were.
  std::string m_entered;
  uint32_t m_enterCount = 0U;
};

}  // namespace iv::gallery
