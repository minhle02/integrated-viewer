#include "iv/config/app/ConfigUpdate.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <utility>
#include <vector>

#include "iv/base/UniqueName.h"
#include "iv/config/app/ExportWriter.h"
#include "iv/config/app/ImportVerdicts.h"
#include "iv/mvu/Overloaded.h"

namespace iv::config {
namespace {

using Cmds = std::vector<ConfigCmd>;

const ListSnapshot* listOf(const Exporting& i_window) {
  if (!i_window.list) {
    return nullptr;
  }
  const auto found = std::ranges::find(i_window.snapshot.lists, *i_window.list,
                                       &ListSnapshot::id);
  return found == i_window.snapshot.lists.end() ? nullptr : &*found;
}

// What the user picked, as a snapshot of its own.
Snapshot picked(const Exporting& i_window) {
  Snapshot out;
  const auto takes = [&i_window](const size_t i_at) {
    return i_at < i_window.take.size() && i_window.take[i_at];
  };
  if (const ListSnapshot* const list = listOf(i_window)) {
    ListSnapshot chosen = *list;
    chosen.items.clear();
    for (size_t at = 0U; at < list->items.size(); ++at) {
      if (takes(at)) {
        chosen.items.push_back(list->items[at]);
      }
    }
    out.lists.push_back(std::move(chosen));
    return out;
  }
  size_t at = 0U;
  for (const ListSnapshot& list : i_window.snapshot.lists) {
    if (takes(at++)) {
      out.lists.push_back(list);
    }
  }
  for (const SettingsSnapshot& part : i_window.snapshot.settings) {
    if (takes(at++)) {
      out.settings.push_back(part);
    }
  }
  return out;
}

void exportOpened(ConfigState& o_state, ExportOpened i_open) {
  Exporting window{.snapshot = std::move(i_open.snapshot),
                   .list = std::move(i_open.list),
                   .take = {}};
  const ListSnapshot* const list = listOf(window);
  const size_t count = list != nullptr ? list->items.size()
                                       : window.snapshot.lists.size() +
                                             window.snapshot.settings.size();
  window.take.assign(count, !i_open.item.has_value());
  if (i_open.item && *i_open.item < count) {
    window.take[*i_open.item] = true;
  }
  o_state.window = std::move(window);
}

void copyPressed(ConfigState& o_state, Cmds& o_cmds) {
  const auto* const window = std::get_if<Exporting>(&o_state.window);
  if (window == nullptr || !std::ranges::contains(window->take, true)) {
    return;
  }
  std::string text = ExportWriter::write(picked(*window));
  o_cmds.emplace_back(SetClipboard{text});
  o_state.window = Copied{std::move(text)};
}

void savePressed(ConfigState& o_state, Cmds& o_cmds) {
  const auto* const window = std::get_if<Exporting>(&o_state.window);
  if (window == nullptr || !std::ranges::contains(window->take, true)) {
    return;
  }
  const std::string name =
      std::format("{}.toml", window->list.value_or("configuration"));
  o_cmds.emplace_back(SaveFile{name, ExportWriter::write(picked(*window))});
  o_state.window = Closed{};
}

void documentRead(ConfigState& o_state, DocumentRead i_read) {
  const auto* const window = std::get_if<Importing>(&o_state.window);
  if (window == nullptr) {
    return;  // closed while the file was read
  }
  Importing back = *window;
  back.error.clear();
  if (!i_read.content) {
    back.error = std::move(i_read.content.error());
    o_state.window = std::move(back);
    return;
  }
  o_state.window = Staged{.source = std::move(i_read.source),
                          .content = std::move(*i_read.content),
                          .back = std::move(back)};
}

// The record with the field, or without it if the text is empty.
kvstorage::Record withField(const kvstorage::Record& i_record,
                            const std::string& i_key, std::string i_text,
                            const bool i_keepEmpty) {
  std::vector<kvstorage::Field> fields = i_record.fields();
  const auto found = std::ranges::find(fields, i_key, &kvstorage::Field::first);
  if (i_text.empty() && !i_keepEmpty) {
    if (found != fields.end()) {
      fields.erase(found);
    }
  } else if (found == fields.end()) {
    fields.emplace_back(i_key, std::move(i_text));
  } else {
    found->second = std::move(i_text);
  }
  return kvstorage::Record{std::move(fields)};
}

StagedItem* itemOf(ConfigState& o_state, const size_t i_list,
                   const size_t i_item) {
  auto* const window = std::get_if<Staged>(&o_state.window);
  if (window == nullptr || i_list >= window->content.lists.size() ||
      i_item >= window->content.lists[i_list].items.size()) {
    return nullptr;
  }
  return &window->content.lists[i_list].items[i_item];
}

void nameEdited(ConfigState& o_state, NameEdited i_edit) {
  StagedItem* const item = itemOf(o_state, i_edit.list, i_edit.item);
  if (item == nullptr) {
    return;
  }
  const StagedList& list =
      std::get<Staged>(o_state.window).content.lists[i_edit.list];
  if (!i_edit.row) {
    item->item.fields =
        withField(item->item.fields, "name", std::move(i_edit.name), true);
  } else if (list.rowsRenamed && *i_edit.row < item->item.rows.size()) {
    kvstorage::Record& row = item->item.rows[*i_edit.row];
    row = withField(row, list.labelKey, std::move(i_edit.name), false);
  }
}

void takeToggled(ConfigState& o_state, const TakeToggled& i_toggle) {
  if (i_toggle.list) {
    if (StagedItem* const item =
            itemOf(o_state, *i_toggle.list, i_toggle.index)) {
      item->take = !item->take;
    }
    return;
  }
  auto* const window = std::get_if<Staged>(&o_state.window);
  if (window != nullptr && i_toggle.index < window->content.settings.size()) {
    bool& take = window->content.settings[i_toggle.index].take;
    take = !take;
  }
}

void switchToggled(ConfigState& o_state, const SwitchToggled& i_toggle) {
  StagedItem* const item = itemOf(o_state, i_toggle.list, i_toggle.item);
  if (item == nullptr) {
    return;
  }
  const std::string& key =
      std::get<Staged>(o_state.window).content.lists[i_toggle.list].switchKey;
  if (key.empty()) {
    return;
  }
  const kvstorage::Scalar* const scalar = item->item.fields.find(key);
  const bool* const on =
      scalar == nullptr ? nullptr : std::get_if<bool>(scalar);
  std::vector<kvstorage::Field> fields = item->item.fields.fields();
  const auto found = std::ranges::find(fields, key, &kvstorage::Field::first);
  if (found == fields.end()) {
    fields.emplace_back(key, true);
  } else {
    found->second = on == nullptr || !*on;
  }
  item->item.fields = kvstorage::Record{std::move(fields)};
}

void applyPressed(ConfigState& o_state, Cmds& o_cmds) {
  auto* const window = std::get_if<Staged>(&o_state.window);
  if (window == nullptr || !ImportVerdicts::addsSomething(window->content)) {
    return;
  }
  for (StagedList& list : window->content.lists) {
    const std::vector<NameVerdict> verdicts = ImportVerdicts::of(list);
    AddItems add{.list = list.id, .items = {}};
    for (size_t at = 0U; at < list.items.size(); ++at) {
      StagedItem& entry = list.items[at];
      if (!entry.take || verdicts[at] != NAME_VERDICT_OK) {
        continue;
      }
      entry.item.fields =
          withField(entry.item.fields, "name",
                    base::UniqueName::tidy(
                        std::get<std::string>(*entry.item.fields.find("name"))),
                    true);
      add.items.push_back(std::move(entry.item));
    }
    if (!add.items.empty()) {
      o_cmds.emplace_back(std::move(add));
    }
  }
  KeepPending keep;
  for (const StagedSettings& part : window->content.settings) {
    if (part.take) {
      keep.tables.insert(keep.tables.end(), part.tables.begin(),
                         part.tables.end());
    }
  }
  if (!keep.tables.empty()) {
    o_cmds.emplace_back(std::move(keep));
    o_state.restartNeeded = true;
  }
  o_state.window = Closed{};
}

}  // namespace

mvu::Step<ConfigState, ConfigCmd> ConfigUpdate::apply(State i_state,
                                                      Msg i_msg) {
  Cmds cmds;
  std::visit(
      mvu::Overloaded{
          [&i_state](SettingsKept&) { i_state.restartNeeded = true; },
          [&i_state](ExportOpened& i_open) {
            exportOpened(i_state, std::move(i_open));
          },
          [&i_state](ImportOpened&) { i_state.window = Importing{}; },
          [&i_state](const ChoiceToggled& i_toggle) {
            auto* const window = std::get_if<Exporting>(&i_state.window);
            if (window != nullptr && i_toggle.index < window->take.size()) {
              window->take[i_toggle.index] = !window->take[i_toggle.index];
            }
          },
          [&i_state, &cmds](CopyPressed&) { copyPressed(i_state, cmds); },
          [&i_state, &cmds](SavePressed&) { savePressed(i_state, cmds); },
          [&i_state](const TabPicked& i_pick) {
            if (auto* const window = std::get_if<Importing>(&i_state.window)) {
              window->tab = i_pick.tab;
              window->error.clear();
            }
          },
          [&i_state](TextEdited& i_edit) {
            if (auto* const window = std::get_if<Importing>(&i_state.window)) {
              window->text = std::move(i_edit.text);
              window->error.clear();
            }
          },
          [&i_state, &cmds](ChooseFilePressed&) {
            if (std::holds_alternative<Importing>(i_state.window)) {
              cmds.emplace_back(ChooseFile{});
            }
          },
          [&i_state, &cmds](NextPressed&) {
            const auto* const window = std::get_if<Importing>(&i_state.window);
            if (window != nullptr && !window->text.empty()) {
              cmds.emplace_back(ReadText{window->text});
            }
          },
          [&i_state](DocumentRead& i_read) {
            documentRead(i_state, std::move(i_read));
          },
          [&i_state](NameEdited& i_edit) {
            nameEdited(i_state, std::move(i_edit));
          },
          [&i_state](const TakeToggled& i_toggle) {
            takeToggled(i_state, i_toggle);
          },
          [&i_state](const SwitchToggled& i_toggle) {
            switchToggled(i_state, i_toggle);
          },
          [&i_state](BackPressed&) {
            if (auto* const window = std::get_if<Staged>(&i_state.window)) {
              Importing back = std::move(window->back);
              i_state.window = std::move(back);
            }
          },
          [&i_state, &cmds](ApplyPressed&) { applyPressed(i_state, cmds); },
          [&i_state](CloseRequested&) { i_state.window = Closed{}; },
          [&cmds](ReloadPressed&) { cmds.emplace_back(Reload{}); },
      },
      i_msg);
  return {std::move(i_state), std::move(cmds)};
}

}  // namespace iv::config
