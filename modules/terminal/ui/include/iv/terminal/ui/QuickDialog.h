#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "iv/mvu/Dispatch.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/ui/Look.h"

namespace iv::terminal {

// What the user asked for in the dialog that only the app can do.
enum QuickTransfer : uint8_t {
  QUICK_TRANSFER_IMPORT = 0,
  QUICK_TRANSFER_EXPORT,
  QUICK_TRANSFER_MAX,
};

// The dialog that edits the groups and the commands. What the user types stays
// here until a button or a change of field sends it as a message.
class QuickDialog {
 public:
  void open() { m_open = true; }
  bool isOpen() const { return m_open; }

  // A transfer closes the dialog.
  std::optional<QuickTransfer> draw(
      const TerminalState& i_state, const ui::Look& i_look,
      const mvu::Dispatch<TerminalMsg>& i_dispatch);

 private:
  // What is typed for one group's commands.
  struct CommandDraft {
    uint32_t command = 0U;  // the one being changed; 0 for a new one
    std::string label;
    std::string text;
  };

  void groupRow(const QuickGroup& i_group, const ui::Look& i_look,
                const mvu::Dispatch<TerminalMsg>& i_dispatch);
  void commandEditor(const QuickGroup& i_group, const ui::Look& i_look,
                     const mvu::Dispatch<TerminalMsg>& i_dispatch);

  bool m_open = false;
  std::string m_newName;
  ui::UserColor m_newColor;
  bool m_newColorSet = false;
  std::map<uint32_t, std::string> m_names;  // names being typed, by group
  std::map<uint32_t, CommandDraft> m_drafts;
};

}  // namespace iv::terminal
