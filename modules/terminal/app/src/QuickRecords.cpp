#include "iv/terminal/app/QuickRecords.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace iv::terminal {
namespace {

constexpr std::string_view ROWS_KEY = "commands";

// The names that version 1 kept, in the order of ui::MarkColor.
constexpr std::array<std::string_view, ui::MARK_COLOR_MAX> MARK_NAMES = {
    "red",  "orange", "yellow", "olive", "green",
    "teal", "blue",   "violet", "pink",  "brown"};

std::string textOf(const kvstorage::Record& i_record,
                   const std::string_view i_key) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  const auto* const text =
      scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
  return text == nullptr ? std::string() : *text;
}

}  // namespace

std::optional<ui::UserColor> QuickRecords::colorOf(
    const std::string_view i_name) {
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

kvstorage::Item QuickRecords::itemOf(const QuickGroup& i_group) {
  kvstorage::Item item{
      .fields = kvstorage::Record{std::vector<kvstorage::Field>{
          {"name", i_group.name},
          {"color", ui::UserColors::name(i_group.color)}}},
      .rowsKey = std::string(ROWS_KEY),
      .rows = {}};
  for (const QuickCommand& command : i_group.commands) {
    item.rows.emplace_back(std::vector<kvstorage::Field>{
        {"label", command.label}, {"command", command.command}});
  }
  return item;
}

NewGroup QuickRecords::groupOf(const kvstorage::Item& i_item) {
  NewGroup group{.name = QuickCommands::trimmed(textOf(i_item.fields, "name")),
                 .color = colorOf(textOf(i_item.fields, "color")),
                 .commands = {}};
  for (const kvstorage::Record& row : i_item.rows) {
    const std::string label = QuickCommands::trimmed(textOf(row, "label"));
    std::string command = textOf(row, "command");
    if (!label.empty() && !QuickCommands::trimmed(command).empty()) {
      group.commands.push_back({0U, label, std::move(command)});
    }
  }
  return group;
}

}  // namespace iv::terminal
