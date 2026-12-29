#include "iv/plugin/host/LogcatPanelSettings.h"

#include <algorithm>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"

namespace iv::plugin {
namespace {

constexpr std::string_view HIDDEN_KEY = "hidden";
constexpr std::string_view OPEN_KEY = "open";
constexpr std::string_view CLOSED_KEY = "closed";

using Names = std::vector<std::string>;

kvstorage::SettingKey keyOf(const std::string_view i_key) {
  return {std::string(LogcatPanelSettings::SECTION), std::string(i_key)};
}

// The names of a list, sorted and each once.
Names namesOf(const kvstorage::Store& i_store, const std::string_view i_key) {
  Names names;
  for (const kvstorage::Scalar& item :
       i_store.getOr(keyOf(i_key), kvstorage::List())) {
    if (const auto* const text = std::get_if<std::string>(&item)) {
      names.push_back(*text);
    }
  }
  std::ranges::sort(names);
  const auto [first, last] = std::ranges::unique(names);
  names.erase(first, last);
  return names;
}

void keep(kvstorage::Store& o_store, const std::string_view i_key,
          const Names& i_names) {
  if (i_names.empty()) {
    o_store.remove(keyOf(i_key));
    return;
  }
  const auto stored = o_store.set(
      keyOf(i_key), kvstorage::List(i_names.begin(), i_names.end()));
  if (!stored) {
    IV_LOG_WARNING("the choice of the logcat panels is not kept: {}",
                   stored.error().message);
  }
}

bool has(const Names& i_names, const std::string_view i_name) {
  return std::ranges::find(i_names, i_name) != i_names.end();
}

// Puts the name in the list, or takes it out.
void put(Names& o_names, const std::string& i_name, const bool i_in) {
  const auto at = std::ranges::lower_bound(o_names, i_name);
  const bool there = at != o_names.end() && *at == i_name;
  if (i_in && !there) {
    o_names.insert(at, i_name);
  } else if (!i_in && there) {
    o_names.erase(at);
  }
}

}  // namespace

LogcatPanelChoice LogcatPanelSettings::read(
    const kvstorage::Store* const i_store) {
  if (i_store == nullptr) {
    return {};
  }
  return {.hidden = namesOf(*i_store, HIDDEN_KEY),
          .open = namesOf(*i_store, OPEN_KEY),
          .closed = namesOf(*i_store, CLOSED_KEY)};
}

void LogcatPanelSettings::write(kvstorage::Store& o_store,
                                const LogcatPanelChoice& i_choice) {
  o_store.setVersion(SECTION, VERSION);
  keep(o_store, HIDDEN_KEY, i_choice.hidden);
  keep(o_store, OPEN_KEY, i_choice.open);
  keep(o_store, CLOSED_KEY, i_choice.closed);
}

bool LogcatPanelSettings::isShown(const LogcatPanelChoice& i_choice,
                                  const std::string_view i_name) {
  return !has(i_choice.hidden, i_name);
}

bool LogcatPanelSettings::isOpen(const LogcatPanelChoice& i_choice,
                                 const std::string_view i_name,
                                 const bool i_alone) {
  return has(i_choice.open, i_name) ||
         (i_alone && !has(i_choice.closed, i_name));
}

void LogcatPanelSettings::setShown(LogcatPanelChoice& o_choice,
                                   const std::string& i_name,
                                   const bool i_shown) {
  put(o_choice.hidden, i_name, !i_shown);
}

void LogcatPanelSettings::setOpen(LogcatPanelChoice& o_choice,
                                  const std::string& i_name,
                                  const bool i_open) {
  put(o_choice.open, i_name, i_open);
  put(o_choice.closed, i_name, !i_open);
}

}  // namespace iv::plugin
