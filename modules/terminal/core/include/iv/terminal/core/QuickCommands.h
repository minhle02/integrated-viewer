#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/ui/UserColor.h"

namespace iv::terminal {

struct QuickCommand {
  uint32_t id = 0U;
  std::string label;
  std::string command;  // may have more than one line

  bool operator==(const QuickCommand&) const = default;
};

struct QuickGroup {
  uint32_t id = 0U;
  std::string name;
  ui::UserColor color;  // Blue, as a true color
  std::vector<QuickCommand> commands;

  bool operator==(const QuickGroup&) const = default;
};

// A command and its group.
struct CommandRef {
  uint32_t group = 0U;
  uint32_t command = 0U;
};

// The edits of the quick commands. Each edit that is not allowed changes
// nothing, and gives false. A name or a label is cut at both ends, and may not
// be empty. Ids are not used again while the app runs: i_nextId is the next
// free one.
class QuickCommands {
 public:
  static bool addGroup(std::vector<QuickGroup>& o_groups, uint32_t& o_nextId,
                       const std::string& i_name, const ui::UserColor i_color);
  static bool changeGroup(std::vector<QuickGroup>& o_groups,
                          const uint32_t i_group, const std::string& i_name,
                          const ui::UserColor i_color);
  static bool removeGroup(std::vector<QuickGroup>& o_groups,
                          const uint32_t i_group);

  // i_command gives the label and the command. Its id is not used: the
  // command gets the next free one.
  static bool addCommand(std::vector<QuickGroup>& o_groups, uint32_t& o_nextId,
                         const uint32_t i_group, const QuickCommand& i_command);
  // i_edit gives the new label and command. Its id is not used.
  static bool changeCommand(std::vector<QuickGroup>& o_groups,
                            const CommandRef& i_ref,
                            const QuickCommand& i_edit);
  static bool removeCommand(std::vector<QuickGroup>& o_groups,
                            const CommandRef& i_ref);

  // Null if there is no such command.
  static const QuickCommand* find(const std::vector<QuickGroup>& i_groups,
                                  const CommandRef& i_ref);
  static const QuickGroup* findGroup(const std::vector<QuickGroup>& i_groups,
                                     const uint32_t i_group);

  // What to type for a command: each line, and Enter after it. A line break at
  // the end of the command does not add another Enter.
  static std::string typed(const std::string& i_command);

  // The true color that the fewest groups have, the first in the order of the
  // hues on a tie. A group in another shade counts for no true color.
  static ui::UserColor nextFreeColor(const std::vector<QuickGroup>& i_groups);

  // One more than the largest id of a group or a command.
  static uint32_t nextIdAfter(const std::vector<QuickGroup>& i_groups);

  // The text without the spaces at both ends.
  static std::string trimmed(const std::string& i_text);
};

}  // namespace iv::terminal
