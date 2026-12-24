#include "iv/terminal/core/QuickCommands.h"

#include <algorithm>
#include <array>
#include <utility>

namespace iv::terminal {
namespace {

constexpr const char* SPACE = " \t\r\n";

QuickGroup* groupOf(std::vector<QuickGroup>& o_groups, const uint32_t i_id) {
  const auto found = std::ranges::find(o_groups, i_id, &QuickGroup::id);
  return found == o_groups.end() ? nullptr : &*found;
}

}  // namespace

std::string QuickCommands::trimmed(const std::string& i_text) {
  const size_t first = i_text.find_first_not_of(SPACE);
  if (first == std::string::npos) {
    return {};
  }
  return i_text.substr(first, i_text.find_last_not_of(SPACE) + 1U - first);
}

bool QuickCommands::addGroup(std::vector<QuickGroup>& o_groups,
                             uint32_t& o_nextId, const std::string& i_name,
                             const ui::UserColor i_color) {
  const std::string name = trimmed(i_name);
  if (name.empty()) {
    return false;
  }
  o_groups.push_back({o_nextId, name, i_color, {}});
  ++o_nextId;
  return true;
}

bool QuickCommands::changeGroup(std::vector<QuickGroup>& o_groups,
                                const uint32_t i_group,
                                const std::string& i_name,
                                const ui::UserColor i_color) {
  QuickGroup* const group = groupOf(o_groups, i_group);
  const std::string name = trimmed(i_name);
  if (group == nullptr || name.empty()) {
    return false;
  }
  group->name = name;
  group->color = i_color;
  return true;
}

bool QuickCommands::removeGroup(std::vector<QuickGroup>& o_groups,
                                const uint32_t i_group) {
  return std::erase_if(o_groups, [i_group](const QuickGroup& i_item) {
           return i_item.id == i_group;
         }) > 0U;
}

bool QuickCommands::addCommand(std::vector<QuickGroup>& o_groups,
                               uint32_t& o_nextId, const uint32_t i_group,
                               const QuickCommand& i_command) {
  QuickGroup* const group = groupOf(o_groups, i_group);
  const std::string label = trimmed(i_command.label);
  if (group == nullptr || label.empty()) {
    return false;
  }
  group->commands.push_back({o_nextId, label, i_command.command});
  ++o_nextId;
  return true;
}

bool QuickCommands::changeCommand(std::vector<QuickGroup>& o_groups,
                                  const CommandRef& i_ref,
                                  const QuickCommand& i_edit) {
  QuickGroup* const group = groupOf(o_groups, i_ref.group);
  const std::string label = trimmed(i_edit.label);
  if (group == nullptr || label.empty()) {
    return false;
  }
  const auto found =
      std::ranges::find(group->commands, i_ref.command, &QuickCommand::id);
  if (found == group->commands.end()) {
    return false;
  }
  found->label = label;
  found->command = i_edit.command;
  return true;
}

bool QuickCommands::removeCommand(std::vector<QuickGroup>& o_groups,
                                  const CommandRef& i_ref) {
  QuickGroup* const group = groupOf(o_groups, i_ref.group);
  if (group == nullptr) {
    return false;
  }
  return std::erase_if(group->commands, [&i_ref](const QuickCommand& i_item) {
           return i_item.id == i_ref.command;
         }) > 0U;
}

const QuickGroup* QuickCommands::findGroup(
    const std::vector<QuickGroup>& i_groups, const uint32_t i_group) {
  const auto found = std::ranges::find(i_groups, i_group, &QuickGroup::id);
  return found == i_groups.end() ? nullptr : &*found;
}

const QuickCommand* QuickCommands::find(const std::vector<QuickGroup>& i_groups,
                                        const CommandRef& i_ref) {
  const QuickGroup* const group = findGroup(i_groups, i_ref.group);
  if (group == nullptr) {
    return nullptr;
  }
  const auto found =
      std::ranges::find(group->commands, i_ref.command, &QuickCommand::id);
  return found == group->commands.end() ? nullptr : &*found;
}

std::string QuickCommands::typed(const std::string& i_command) {
  std::string text = i_command;
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.pop_back();
  }
  std::string out;
  for (size_t at = 0U; at < text.size(); ++at) {
    if (text[at] == '\r' && at + 1U < text.size() && text[at + 1U] == '\n') {
      continue;  // "\r\n" is one Enter
    }
    out.push_back(text[at] == '\n' ? '\r' : text[at]);
  }
  out.push_back('\r');
  return out;
}

ui::UserColor QuickCommands::nextFreeColor(
    const std::vector<QuickGroup>& i_groups) {
  std::array<uint32_t, ui::USER_HUE_MAX> counts{};
  for (const QuickGroup& group : i_groups) {
    if (group.color.shade == ui::USER_SHADE_TRUE) {
      ++counts[group.color.hue];
    }
  }
  size_t best = 0U;
  for (size_t color = 1U; color < counts.size(); ++color) {
    if (counts[color] < counts[best]) {
      best = color;
    }
  }
  return {static_cast<ui::UserHue>(best), ui::USER_SHADE_TRUE};
}

uint32_t QuickCommands::nextIdAfter(const std::vector<QuickGroup>& i_groups) {
  uint32_t largest = 0U;
  for (const QuickGroup& group : i_groups) {
    largest = std::max(largest, group.id);
    for (const QuickCommand& command : group.commands) {
      largest = std::max(largest, command.id);
    }
  }
  return largest + 1U;
}

}  // namespace iv::terminal
