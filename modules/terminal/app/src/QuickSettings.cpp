#include "iv/terminal/app/QuickSettings.h"

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Log.h"
#include "iv/kvstorage/Value.h"

namespace iv::terminal {
namespace {

constexpr std::string_view OPEN_KEY = "open";
constexpr std::string_view GROUPS_KEY = "groups";
constexpr std::string_view COMMANDS_KEY = "commands";

// The names that version 1 kept, in the order of ui::MarkColor.
constexpr std::array<std::string_view, ui::MARK_COLOR_MAX> MARK_NAMES = {
    "red",  "orange", "yellow", "olive", "green",
    "teal", "blue",   "violet", "pink",  "brown"};

// A user color, or the one that takes the place of an old mark.
std::optional<ui::UserColor> colorOf(const std::string_view i_name) {
  if (const std::optional<ui::UserColor> color = ui::UserColors::find(i_name)) {
    return color;
  }
  const auto found = std::ranges::find(MARK_NAMES, i_name);
  if (found == MARK_NAMES.end()) {
    return std::nullopt;
  }
  return ui::UserColors::fromMark(
      static_cast<ui::MarkColor>(found - MARK_NAMES.begin()));
}

const std::string* textOf(const kvstorage::Record& i_record,
                          const std::string_view i_key) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  return scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
}

std::optional<int64_t> numberOf(const kvstorage::Record& i_record,
                                const std::string_view i_key) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  const int64_t* const number =
      scalar == nullptr ? nullptr : std::get_if<int64_t>(scalar);
  if (number == nullptr) {
    return std::nullopt;
  }
  return *number;
}

const kvstorage::Records* recordsOf(const kvstorage::Store& i_store,
                                    const std::string_view i_key,
                                    std::optional<kvstorage::Value>& o_hold) {
  o_hold =
      i_store.get({std::string(QuickSettings::SECTION), std::string(i_key)});
  return o_hold ? std::get_if<kvstorage::Records>(&*o_hold) : nullptr;
}

constexpr int64_t LARGEST_ID = 0x7FFFFFFF;

// Keeps one key of the section. A value that does not fit is left out, and
// said in the log.
void put(kvstorage::Store& o_store, const std::string_view i_key,
         kvstorage::Value i_value) {
  const auto stored =
      o_store.set({std::string(QuickSettings::SECTION), std::string(i_key)},
                  std::move(i_value));
  if (!stored) {
    IV_LOG_WARNING("the quick commands are not kept: {}",
                   stored.error().message);
  }
}

}  // namespace

std::string QuickSettings::colorName(const ui::UserColor i_color) {
  return ui::UserColors::name(i_color);
}

TerminalState QuickSettings::read(const kvstorage::Store* const i_store) {
  TerminalState state;
  if (i_store == nullptr) {
    return state;
  }
  std::optional<kvstorage::Value> hold;
  std::set<uint32_t> used;
  // The ids that the file gives are read as they are, so that the open tabs
  // stay on their groups. A group with a bad id gets one past the largest.
  uint32_t largest = 0U;
  std::vector<bool> fresh;  // for each group: it has no id of its own
  if (const auto* const groups = recordsOf(*i_store, GROUPS_KEY, hold)) {
    for (const kvstorage::Record& record : *groups) {
      const std::string* const name = textOf(record, "name");
      if (name == nullptr || QuickCommands::trimmed(*name).empty()) {
        continue;
      }
      QuickGroup group;
      group.name = QuickCommands::trimmed(*name);
      const std::string* const color = textOf(record, "color");
      group.color =
          (color ? colorOf(*color) : std::nullopt).value_or(ui::UserColor{});
      const std::optional<int64_t> id = numberOf(record, "id");
      bool isFresh = true;
      if (id && *id > 0 && *id <= LARGEST_ID &&
          !used.contains(static_cast<uint32_t>(*id))) {
        group.id = static_cast<uint32_t>(*id);
        used.insert(group.id);
        largest = std::max(largest, group.id);
        isFresh = false;
      }
      fresh.push_back(isFresh);
      state.groups.push_back(std::move(group));
    }
  }
  for (size_t index = 0U; index < state.groups.size(); ++index) {
    if (fresh[index]) {
      state.groups[index].id = ++largest;
    }
  }
  uint32_t nextId = largest + 1U;
  if (const auto* const commands = recordsOf(*i_store, COMMANDS_KEY, hold)) {
    for (const kvstorage::Record& record : *commands) {
      const std::optional<int64_t> group = numberOf(record, "group");
      const std::string* const label = textOf(record, "label");
      const std::string* const text = textOf(record, "command");
      if (!group || label == nullptr || text == nullptr || *group <= 0 ||
          *group > LARGEST_ID) {
        continue;
      }
      // A command whose group is not there is dropped.
      QuickCommands::addCommand(state.groups, nextId,
                                static_cast<uint32_t>(*group),
                                {0U, *label, *text});
    }
  }
  state.nextId = nextId;
  const std::optional<kvstorage::Value> open =
      i_store->get({std::string(SECTION), std::string(OPEN_KEY)});
  const auto* const list =
      open ? std::get_if<kvstorage::List>(&*open) : nullptr;
  if (list != nullptr) {
    for (const kvstorage::Scalar& scalar : *list) {
      const int64_t* const id = std::get_if<int64_t>(&scalar);
      if (id == nullptr || *id <= 0 || *id > LARGEST_ID) {
        continue;
      }
      const auto group = static_cast<uint32_t>(*id);
      if (QuickCommands::findGroup(state.groups, group) != nullptr &&
          std::ranges::find(state.openGroups, group) ==
              state.openGroups.end()) {
        state.openGroups.push_back(group);
      }
    }
  }
  return state;
}

void QuickSettings::write(kvstorage::Store& o_store,
                          const std::vector<QuickGroup>& i_groups,
                          const std::vector<uint32_t>& i_open) {
  kvstorage::List open;
  for (const uint32_t group : i_open) {
    open.emplace_back(static_cast<int64_t>(group));
  }
  kvstorage::Records groups;
  kvstorage::Records commands;
  for (const QuickGroup& group : i_groups) {
    groups.emplace_back(
        std::vector<kvstorage::Field>{{"id", static_cast<int64_t>(group.id)},
                                      {"name", group.name},
                                      {"color", colorName(group.color)}});
    for (const QuickCommand& command : group.commands) {
      commands.emplace_back(std::vector<kvstorage::Field>{
          {"group", static_cast<int64_t>(group.id)},
          {"label", command.label},
          {"command", command.command}});
    }
  }
  o_store.setVersion(SECTION, VERSION);
  put(o_store, OPEN_KEY, std::move(open));
  put(o_store, GROUPS_KEY, std::move(groups));
  put(o_store, COMMANDS_KEY, std::move(commands));
}

}  // namespace iv::terminal
