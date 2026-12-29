#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "MemoryKvBackend.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/host/LogcatPanelSettings.h"

namespace iv::plugin {

using Names = std::vector<std::string>;

TEST_CASE("LogcatPanelSettings: with no store or no section, nothing is set") {
  CHECK(LogcatPanelSettings::read(nullptr) == LogcatPanelChoice{});
  kvstorage::MemoryKvBackend backend;
  const auto store = kvstorage::Store::open(backend);
  CHECK(LogcatPanelSettings::read(&store) == LogcatPanelChoice{});
}

TEST_CASE("LogcatPanelSettings: a panel not touched is open only alone") {
  LogcatPanelChoice choice;
  CHECK(LogcatPanelSettings::isShown(choice, "a"));
  CHECK(LogcatPanelSettings::isOpen(choice, "a", true));
  CHECK_FALSE(LogcatPanelSettings::isOpen(choice, "a", false));
  // What the user did stays, alone or not.
  LogcatPanelSettings::setOpen(choice, "a", false);
  CHECK_FALSE(LogcatPanelSettings::isOpen(choice, "a", true));
  LogcatPanelSettings::setOpen(choice, "a", true);
  CHECK(LogcatPanelSettings::isOpen(choice, "a", false));
  CHECK(choice == LogcatPanelChoice{.hidden = {}, .open = {"a"}, .closed = {}});
}

TEST_CASE("LogcatPanelSettings: what is written reads back the same") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  LogcatPanelChoice choice;
  for (const char* const name : {"c", "a", "b", "a"}) {
    LogcatPanelSettings::setShown(choice, name, false);
  }
  LogcatPanelSettings::setOpen(choice, "b", true);
  LogcatPanelSettings::setOpen(choice, "a", false);
  CHECK(choice.hidden == Names{"a", "b", "c"});
  LogcatPanelSettings::write(store, choice);
  CHECK(LogcatPanelSettings::read(&store) == choice);
  // An empty list leaves no key.
  choice = {};
  LogcatPanelSettings::write(store, choice);
  CHECK(LogcatPanelSettings::read(&store) == choice);
}

TEST_CASE(
    "LogcatPanelSettings: a list with other things is read as it can be") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.logcat-panels"] =
      "version = 1\nhidden = ['b', 3, 'a', 'b']\nopen = 'x'\n";
  const auto store = kvstorage::Store::open(backend);
  const LogcatPanelChoice choice = LogcatPanelSettings::read(&store);
  CHECK(choice.hidden == Names{"a", "b"});
  CHECK(choice.open.empty());
}

}  // namespace iv::plugin
