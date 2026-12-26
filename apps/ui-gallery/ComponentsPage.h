#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/ui/Look.h"
#include "iv/ui/Splitter.h"
#include "iv/ui/UserColor.h"

namespace iv::gallery {

// The UI kit's components, arranged roughly as the viewer will arrange them,
// with made-up filters and files. They work, and change only this page.
class ComponentsPage {
 public:
  ComponentsPage();

  void draw(const ui::Look& i_look);

  void openDialog() { m_dialog = true; }
  void openMenu() { m_menu = true; }

 private:
  struct Filter {
    std::string name;
    bool on = true;
    std::optional<ui::UserLook> look;
  };

  struct Node {
    std::string name;
    uint32_t depth = 0U;
    bool folder = false;
    bool expanded = false;
    bool checked = false;
    std::string size;
  };

  void drawExplorer(const ui::Look& i_look);
  void drawToolbar(const ui::Look& i_look);
  void drawFilters(const ui::Look& i_look);
  void drawFiles(const ui::Look& i_look);
  void drawBookmarks(const ui::Look& i_look);
  void drawControls(const ui::Look& i_look);
  void drawDevices(const ui::Look& i_look);
  void drawFields(const ui::Look& i_look);
  void drawStatus(const ui::Look& i_look) const;
  void drawDialog(const ui::Look& i_look);
  void drawMenu(const ui::Look& i_look);

  std::vector<Filter> m_filters;
  std::vector<std::string> m_files;
  std::vector<Node> m_nodes;
  uint32_t m_tab = 0U;
  size_t m_selected = 0U;
  // V, D, I, W, E, F and S.
  std::array<bool, 7> m_levels = {};
  bool m_matchCase = false;
  bool m_pluginOn = true;
  uint32_t m_kind = 0U;
  ui::UserColor m_color{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE};
  uint32_t m_style = ui::USER_COLOR_STYLE_TEXT;
  std::string m_tag;
  std::string m_pattern = "(timeout";
  size_t m_device = 0U;
  bool m_dialog = false;
  bool m_menu = false;  // asked for, and not yet opened
  std::string m_name;
  std::string m_message;
  float m_panelWidth = 260.0F;
  float m_resultsHeight = 140.0F;
  ui::SplitterMemory m_panelSplitter;
  ui::SplitterMemory m_resultsSplitter;
};

}  // namespace iv::gallery
