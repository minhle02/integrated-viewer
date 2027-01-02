#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct DialogSpec {
  const char* id = "dialog";
  std::string_view title = {};
  // Whether it is to be shown. The caller keeps this.
  bool open = false;
  float width = 360.0F;
};

struct DialogResult {
  // The dialog is on screen: draw its content, then call end().
  bool visible = false;
  // Escape was pressed, which asks for it to be closed.
  bool dismissed = false;
  // Enter was pressed outside a text field, which asks for its main action.
  bool accepted = false;
};

// A box in the middle of the window that takes all input while it is there.
class Dialog {
 public:
  static DialogResult begin(const DialogSpec& i_spec, const Look& i_look);
  // Only after a begin() that was visible.
  static void end();

  // Whether any dialog is on screen, of whoever drew it.
  static bool isOpen();
};

}  // namespace iv::ui
