#include "iv/terminal/app/TerminalUpdate.h"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/UniqueName.h"
#include "iv/mvu/Overloaded.h"

namespace iv::terminal {
namespace {

using Step = mvu::Step<TerminalState, TerminalCmd>;

constexpr const char* RESTARTING_ROOT = "Restarting adbd as root…";
constexpr const char* RESTARTING_SHELL = "Restarting adbd as shell…";
constexpr const char* DEVICE_BACK = "The device is back. A new shell started.";
constexpr const char* SHELL_ENDED = "The shell ended";

bool isReady(const TerminalState& i_state, const std::string& i_serial) {
  return std::ranges::any_of(
      i_state.devices, [&i_serial](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

uint64_t ticketOf(const ShellEvent& i_event) {
  return std::visit([](const auto& i_one) { return i_one.ticket; }, i_event);
}

std::string endText(const Ended& i_ended) {
  if (i_ended.error) {
    return i_ended.error->message;
  }
  if (i_ended.exitCode) {
    return std::string(SHELL_ENDED) + " (exit code " +
           std::to_string(*i_ended.exitCode) + ")";
  }
  return SHELL_ENDED;
}

SaveQuick saveOf(const TerminalState& i_state) {
  return {i_state.groups, i_state.openGroups};
}

ShellRequest requestOf(const TerminalState& i_state) {
  return {i_state.chosen.value_or(std::string()), i_state.cols, i_state.rows,
          i_state.ticket};
}

Step startPressed(TerminalState i_state) {
  if (!TerminalUpdate::canStart(i_state)) {
    return {std::move(i_state), {}};
  }
  ++i_state.ticket;
  i_state.phase = ShellStarting{};
  i_state.isRoot.reset();
  StartShell start{requestOf(i_state), false};
  return {std::move(i_state), {std::move(start)}};
}

Step stopPressed(TerminalState i_state) {
  if (!TerminalUpdate::isActive(i_state)) {
    return {std::move(i_state), {}};
  }
  if (i_state.restarting) {
    // The shell ends by itself with the daemon: none starts when the device is
    // back.
    i_state.restarting->shellBefore = false;
  } else {
    // The news of the shell that ends no longer counts.
    ++i_state.ticket;
  }
  i_state.phase = ShellIdle{};
  return {std::move(i_state), {StopShell{}}};
}

Step restartPressed(TerminalState i_state, const ports::AdbdUser i_user) {
  if (!TerminalUpdate::canRestartAdbd(i_state)) {
    return {std::move(i_state), {}};
  }
  i_state.restarting = AdbdRestart{i_user, TerminalUpdate::isActive(i_state)};
  std::vector<TerminalCmd> out;
  out.emplace_back(RestartAdbd{i_state.chosen.value_or(std::string()), i_user,
                               i_state.ticket});
  out.emplace_back(
      Note{i_state.ticket,
           i_user == ports::ADBD_USER_ROOT ? RESTARTING_ROOT : RESTARTING_SHELL,
           false});
  return {std::move(i_state), std::move(out)};
}

Step deviceChosen(TerminalState i_state, const DeviceChosen& i_choice) {
  if (TerminalUpdate::isActive(i_state) || i_state.restarting ||
      !isReady(i_state, i_choice.serial)) {
    return {std::move(i_state), {}};
  }
  i_state.chosen = i_choice.serial;
  return {std::move(i_state), {}};
}

Step devicesChanged(TerminalState i_state, const DevicesChanged& i_changed) {
  i_state.devices = i_changed.snapshot.devices;
  i_state.devicesError = i_changed.snapshot.error;
  // A device that is gone cannot stay picked, unless a shell of it runs, or its
  // daemon restarts: the device is away for a while then.
  if (i_state.chosen && !TerminalUpdate::isActive(i_state) &&
      !i_state.restarting &&
      !isReady(i_state, i_state.chosen.value_or(std::string())) &&
      !i_state.devicesError) {
    i_state.chosen.reset();
    i_state.isRoot.reset();
  }
  return {std::move(i_state), {}};
}

Step typed(TerminalState i_state, const Typed& i_typed) {
  if (!TerminalUpdate::isRunning(i_state) || i_typed.bytes.empty()) {
    return {std::move(i_state), {}};
  }
  return {std::move(i_state), {WriteShell{i_typed.bytes}}};
}

Step screenSized(TerminalState i_state, const ScreenSized& i_size) {
  i_state.cols = i_size.cols;
  i_state.rows = i_size.rows;
  if (!TerminalUpdate::isRunning(i_state)) {
    return {std::move(i_state), {}};
  }
  return {std::move(i_state), {ResizeShell{i_size.cols, i_size.rows}}};
}

Step quickPressed(TerminalState i_state, const QuickPressed& i_press) {
  if (!TerminalUpdate::isRunning(i_state)) {
    return {std::move(i_state), {}};
  }
  const QuickCommand* const command =
      QuickCommands::find(i_state.groups, {i_press.group, i_press.command});
  if (command == nullptr) {
    return {std::move(i_state), {}};
  }
  WriteShell write{QuickCommands::typed(command->command)};
  ++i_state.focusRequest;
  return {std::move(i_state), {std::move(write)}};
}

Step tabToggled(TerminalState i_state, const TabToggled& i_toggle) {
  if (QuickCommands::findGroup(i_state.groups, i_toggle.group) == nullptr) {
    return {std::move(i_state), {}};
  }
  const auto open = std::ranges::find(i_state.openGroups, i_toggle.group);
  if (open == i_state.openGroups.end()) {
    i_state.openGroups.push_back(i_toggle.group);
  } else {
    i_state.openGroups.erase(open);
  }
  SaveQuick save = saveOf(i_state);
  return {std::move(i_state), {std::move(save)}};
}

// The result of an edit of the groups: nothing changed, or save them.
Step edited(TerminalState i_state, const bool i_changed) {
  if (!i_changed) {
    return {std::move(i_state), {}};
  }
  SaveQuick save = saveOf(i_state);
  return {std::move(i_state), {std::move(save)}};
}

Step groupRemoved(TerminalState i_state, const GroupRemoved& i_remove) {
  if (!QuickCommands::removeGroup(i_state.groups, i_remove.group)) {
    return {std::move(i_state), {}};
  }
  std::erase(i_state.openGroups, i_remove.group);
  SaveQuick save = saveOf(i_state);
  return {std::move(i_state), {std::move(save)}};
}

// Puts the group at the end, with new IDs.
void append(std::vector<QuickGroup>& o_groups, uint32_t& o_nextId,
            const NewGroup& i_group, const ui::UserColor i_color) {
  if (!QuickCommands::addGroup(o_groups, o_nextId, i_group.name,
                               i_group.color.value_or(i_color))) {
    return;
  }
  const uint32_t added = o_groups.back().id;
  for (const QuickCommand& command : i_group.commands) {
    QuickCommands::addCommand(o_groups, o_nextId, added, command);
  }
}

Step groupsImported(TerminalState i_state, const GroupsImported& i_import) {
  const size_t before = i_state.groups.size();
  for (const NewGroup& group : i_import.groups) {
    append(i_state.groups, i_state.nextId, group,
           QuickCommands::nextFreeColor(i_state.groups));
  }
  const bool changed = i_state.groups.size() != before;
  return edited(std::move(i_state), changed);
}

// Whether a group of an apply says what a group already is.
bool sameGroup(const QuickGroup& i_old, const NewGroup& i_new) {
  return i_old.name == i_new.name &&
         (!i_new.color || *i_new.color == i_old.color) &&
         std::ranges::equal(
             i_old.commands, i_new.commands,
             [](const QuickCommand& i_left, const QuickCommand& i_right) {
               return i_left.label == i_right.label &&
                      i_left.command == i_right.command;
             });
}

// The old group with what a group of an apply says. It keeps its ID, so that
// its tab stays open.
QuickGroup replaced(const QuickGroup& i_old, const NewGroup& i_new,
                    uint32_t& o_nextId) {
  if (sameGroup(i_old, i_new)) {
    return i_old;
  }
  QuickGroup group{i_old.id, i_new.name, i_new.color.value_or(i_old.color), {}};
  for (const QuickCommand& command : i_new.commands) {
    group.commands.push_back({o_nextId++, command.label, command.command});
  }
  return group;
}

Step groupsPut(TerminalState i_state, const GroupsPut& i_put) {
  std::vector<std::string> have;
  have.reserve(i_state.groups.size());
  for (const QuickGroup& group : i_state.groups) {
    have.push_back(group.name);
  }
  std::vector<std::string> wanted;
  wanted.reserve(i_put.groups.size());
  for (const NewGroup& group : i_put.groups) {
    wanted.push_back(group.name);
  }
  const auto pairs = base::UniqueName::pairs(have, wanted);
  std::vector<QuickGroup> next =
      i_put.replaceAll ? std::vector<QuickGroup>() : i_state.groups;
  for (size_t at = 0U; at < i_put.groups.size(); ++at) {
    const NewGroup& group = i_put.groups[at];
    const auto pair = pairs[at];
    if (!pair) {
      append(next, i_state.nextId, group, QuickCommands::nextFreeColor(next));
      continue;
    }
    QuickGroup now = replaced(i_state.groups[*pair], group, i_state.nextId);
    if (i_put.replaceAll) {
      next.push_back(std::move(now));
    } else {
      next[*pair] = std::move(now);
    }
  }
  if (next == i_state.groups) {
    return {std::move(i_state), {}};
  }
  i_state.groups = std::move(next);
  std::erase_if(i_state.openGroups, [&i_state](const uint32_t i_group) {
    return QuickCommands::findGroup(i_state.groups, i_group) == nullptr;
  });
  return edited(std::move(i_state), true);
}

// The news of a daemon that restarts.
Step adbdAnswer(TerminalState i_state, const AdbdAnswer& i_answer) {
  if (!i_answer.restarting) {
    // "adbd is already running as root", "cannot run as root in production
    // builds": nothing restarts, and the shell goes on.
    i_state.restarting.reset();
    Note note{i_state.ticket, i_answer.text, false};
    return {std::move(i_state), {std::move(note)}};
  }
  // The old shell ends next: that is not an error.
  std::vector<TerminalCmd> out;
  out.emplace_back(Note{i_state.ticket, i_answer.text, false});
  out.emplace_back(Note{
      i_state.ticket,
      "Waiting for " + i_state.chosen.value_or(std::string()) + "…", false});
  return {std::move(i_state), std::move(out)};
}

Step adbdBack(TerminalState i_state, const AdbdBack& i_back) {
  const bool again = i_state.restarting && i_state.restarting->shellBefore &&
                     !i_back.error && i_state.chosen;
  i_state.restarting.reset();
  if (!again) {
    std::vector<TerminalCmd> out;
    if (i_back.error) {
      out.emplace_back(Note{i_state.ticket, i_back.error->message, true});
    }
    return {std::move(i_state), std::move(out)};
  }
  ++i_state.ticket;
  i_state.phase = ShellStarting{};
  i_state.isRoot.reset();
  std::vector<TerminalCmd> out;
  out.emplace_back(Note{i_state.ticket, DEVICE_BACK, false});
  out.emplace_back(StartShell{requestOf(i_state), true});
  return {std::move(i_state), std::move(out)};
}

Step shellEnded(TerminalState i_state, const Ended& i_ended) {
  if (std::holds_alternative<ShellIdle>(i_state.phase)) {
    return {std::move(i_state), {}};  // the user stopped it
  }
  if (i_state.restarting) {
    // The daemon restarts, and takes the shell with it: expected.
    i_state.phase = ShellIdle{};
    return {std::move(i_state), {}};
  }
  i_state.phase = ShellEnded{i_ended.exitCode, i_ended.error};
  Note note{i_state.ticket, endText(i_ended), i_ended.error.has_value()};
  return {std::move(i_state), {std::move(note)}};
}

// The news of the shell asked for last.
Step fromShell(TerminalState i_state, const ShellEvent& i_event) {
  if (ticketOf(i_event) != i_state.ticket) {
    return {std::move(i_state), {}};  // an old shell
  }
  if (std::holds_alternative<Started>(i_event)) {
    if (!std::holds_alternative<ShellStarting>(i_state.phase)) {
      return {std::move(i_state), {}};
    }
    i_state.phase = ShellRunning{};
    // The screen can change its size while the shell starts. The shell was
    // opened with the size of the request, so give it the size of now.
    const uint16_t cols = i_state.cols;
    const uint16_t rows = i_state.rows;
    return {std::move(i_state), {ResizeShell{cols, rows}}};
  }
  if (const auto* const user = std::get_if<UserKnown>(&i_event)) {
    i_state.isRoot = user->isRoot;
    return {std::move(i_state), {}};
  }
  if (const auto* const ended = std::get_if<Ended>(&i_event)) {
    return shellEnded(std::move(i_state), *ended);
  }
  if (const auto* const answer = std::get_if<AdbdAnswer>(&i_event)) {
    return adbdAnswer(std::move(i_state), *answer);
  }
  return adbdBack(std::move(i_state), std::get<AdbdBack>(i_event));
}

}  // namespace

mvu::Step<TerminalState, TerminalCmd> TerminalUpdate::apply(State i_state,
                                                            const Msg& i_msg) {
  return std::visit(
      mvu::Overloaded{
          [&i_state](const DeviceChosen& i_choice) {
            return deviceChosen(std::move(i_state), i_choice);
          },
          [&i_state](const StartPressed&) {
            return startPressed(std::move(i_state));
          },
          [&i_state](const StopPressed&) {
            return stopPressed(std::move(i_state));
          },
          [&i_state](const RetryPressed&) {
            return Step{std::move(i_state), {RetryDevices{}}};
          },
          [&i_state](const RootPressed&) {
            return restartPressed(std::move(i_state), ports::ADBD_USER_ROOT);
          },
          [&i_state](const UnrootPressed&) {
            return restartPressed(std::move(i_state), ports::ADBD_USER_SHELL);
          },
          [&i_state](const Typed& i_typed) {
            return typed(std::move(i_state), i_typed);
          },
          [&i_state](const ScreenSized& i_size) {
            return screenSized(std::move(i_state), i_size);
          },
          [&i_state](const QuickPressed& i_press) {
            return quickPressed(std::move(i_state), i_press);
          },
          [&i_state](const TabToggled& i_toggle) {
            return tabToggled(std::move(i_state), i_toggle);
          },
          [&i_state](const GroupAdded& i_add) {
            const bool changed = QuickCommands::addGroup(
                i_state.groups, i_state.nextId, i_add.name, i_add.color);
            return edited(std::move(i_state), changed);
          },
          [&i_state](const GroupChanged& i_change) {
            const bool changed = QuickCommands::changeGroup(
                i_state.groups, i_change.group, i_change.name, i_change.color);
            return edited(std::move(i_state), changed);
          },
          [&i_state](const GroupRemoved& i_remove) {
            return groupRemoved(std::move(i_state), i_remove);
          },
          [&i_state](const GroupsImported& i_import) {
            return groupsImported(std::move(i_state), i_import);
          },
          [&i_state](const GroupsPut& i_put) {
            return groupsPut(std::move(i_state), i_put);
          },
          [&i_state](const CommandAdded& i_add) {
            const bool changed = QuickCommands::addCommand(
                i_state.groups, i_state.nextId, i_add.group,
                {0U, i_add.label, i_add.command});
            return edited(std::move(i_state), changed);
          },
          [&i_state](const CommandChanged& i_change) {
            const bool changed = QuickCommands::changeCommand(
                i_state.groups, {i_change.group, i_change.command},
                {0U, i_change.label, i_change.text});
            return edited(std::move(i_state), changed);
          },
          [&i_state](const CommandRemoved& i_remove) {
            const bool changed = QuickCommands::removeCommand(
                i_state.groups, {i_remove.group, i_remove.command});
            return edited(std::move(i_state), changed);
          },
          [&i_state](const DevicesChanged& i_changed) {
            return devicesChanged(std::move(i_state), i_changed);
          },
          [&i_state](const FromShell& i_from) {
            return fromShell(std::move(i_state), i_from.event);
          },
      },
      i_msg);
}

bool TerminalUpdate::isActive(const State& i_state) {
  return std::holds_alternative<ShellStarting>(i_state.phase) ||
         std::holds_alternative<ShellRunning>(i_state.phase);
}

bool TerminalUpdate::isRunning(const State& i_state) {
  return std::holds_alternative<ShellRunning>(i_state.phase);
}

bool TerminalUpdate::canRestartAdbd(const State& i_state) {
  return i_state.chosen && !i_state.restarting &&
         isReady(i_state, i_state.chosen.value_or(std::string()));
}

bool TerminalUpdate::canStart(const State& i_state) {
  return !isActive(i_state) && canRestartAdbd(i_state);
}

}  // namespace iv::terminal
