#include "QuickGroupsPart.h"

#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/terminal/app/QuickRecords.h"
#include "iv/terminal/app/QuickSettings.h"

namespace iv::apps {
namespace {

using terminal::NewGroup;
using terminal::QuickRecords;

std::vector<NewGroup> groupsOf(const std::vector<kvstorage::Item>& i_items) {
  std::vector<NewGroup> groups;
  groups.reserve(i_items.size());
  for (const kvstorage::Item& item : i_items) {
    groups.push_back(QuickRecords::groupOf(item));
  }
  return groups;
}

// The item as the terminal reads it. A group with no color stays without.
kvstorage::Item clean(const kvstorage::Item& i_item) {
  const NewGroup group = QuickRecords::groupOf(i_item);
  kvstorage::Item item = QuickRecords::itemOf(
      {0U, group.name, group.color.value_or(ui::UserColor{}), group.commands});
  if (!group.color) {
    item.fields =
        kvstorage::Record{std::vector<kvstorage::Field>{{"name", group.name}}};
  }
  return item;
}

config::RowText describe(const kvstorage::Record& i_row) {
  const kvstorage::Scalar* const scalar = i_row.find("command");
  const auto* const command =
      scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
  return {"", command == nullptr ? std::string() : *command};
}

}  // namespace

config::ListPart QuickGroupsPart::make(
    const std::function<const terminal::TerminalState&()>& i_read,
    const std::function<void(terminal::TerminalMsg)>& i_send) {
  return {.id = std::string(ID),
          .title = "Quick commands",
          .note = "Groups of quick commands",
          .rowsKey = "commands",
          .labelKey = "label",
          .switchKey = "",
          .version = terminal::QuickSettings::VERSION,
          .rowsRenamed = false,
          .uniqueNames = false,
          .mayBeEmpty = true,
          .items =
              [i_read] {
                std::vector<kvstorage::Item> items;
                for (const terminal::QuickGroup& group : i_read().groups) {
                  items.push_back(QuickRecords::itemOf(group));
                }
                return items;
              },
          .clean = [](const kvstorage::Item& i_item,
                      int64_t) { return clean(i_item); },
          .describe = describe,
          .room = [] { return config::NO_LIMIT; },
          .add =
              [i_send](const std::vector<kvstorage::Item>& i_items) {
                i_send(terminal::GroupsImported{groupsOf(i_items)});
              },
          .put =
              [i_send](const std::vector<kvstorage::Item>& i_items,
                       const bool i_replaceAll) {
                i_send(terminal::GroupsPut{groupsOf(i_items), i_replaceAll});
              }};
}

}  // namespace iv::apps
