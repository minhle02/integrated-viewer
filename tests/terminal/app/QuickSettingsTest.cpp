#include <catch2/catch_test_macros.hpp>
#include <string>

#include "MemoryKvBackend.h"
#include "iv/kvstorage/Store.h"
#include "iv/terminal/app/QuickSettings.h"

namespace iv::terminal {
namespace {

constexpr const char* FILE_TEXT = R"(version = 1
open = [1]

[[groups]]
id = 1
name = 'group 1'
color = 'blue'

[[groups]]
id = 2
name = 'group 2'
color = 'green'

[[commands]]
group = 1
label = 'command 1'
command = 'echo "This is a command"'

[[commands]]
group = 2
label = 'another group-cmd'
command = '''
cd /data/local/tmp
ls -la
'''
)";

}  // namespace

TEST_CASE("QuickSettings: the text of the file is read") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["terminal.quick"] = FILE_TEXT;
  const auto store = kvstorage::Store::open(backend);
  const TerminalState state = QuickSettings::read(&store);
  REQUIRE(state.groups.size() == 2U);
  CHECK(state.groups[0].id == 1U);
  CHECK(state.groups[0].name == "group 1");
  CHECK(state.groups[0].color == ui::MARK_COLOR_BLUE);
  CHECK(state.groups[1].color == ui::MARK_COLOR_GREEN);
  REQUIRE(state.groups[0].commands.size() == 1U);
  CHECK(state.groups[0].commands[0].label == "command 1");
  CHECK(state.groups[0].commands[0].command == "echo \"This is a command\"");
  REQUIRE(state.groups[1].commands.size() == 1U);
  CHECK(state.groups[1].commands[0].command == "cd /data/local/tmp\nls -la\n");
  CHECK(state.openGroups == std::vector<uint32_t>{1U});
  // One more than the largest id, of a group or of a command.
  CHECK(state.nextId == QuickCommands::nextIdAfter(state.groups));
}

TEST_CASE("QuickSettings: what is written reads back the same") {
  kvstorage::MemoryKvBackend source;
  source.texts["terminal.quick"] = FILE_TEXT;
  const auto sourceStore = kvstorage::Store::open(source);
  const TerminalState first = QuickSettings::read(&sourceStore);

  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  QuickSettings::write(store, first.groups, first.openGroups);
  store.flush();
  REQUIRE(backend.saves > 0);
  const auto again = kvstorage::Store::open(backend);
  const TerminalState second = QuickSettings::read(&again);
  CHECK(second.groups == first.groups);
  CHECK(second.openGroups == first.openGroups);
  const std::string& text = backend.texts["terminal.quick"];
  CHECK(text.find("version = 1") != std::string::npos);
  CHECK(text.find("color = 'green'") != std::string::npos);
}

TEST_CASE(
    "QuickSettings: a command with no group is dropped, a group with no "
    "commands stays") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["terminal.quick"] = R"(version = 1
[[groups]]
id = 3
name = 'empty'
color = 'red'
[[commands]]
group = 9
label = 'lost'
command = 'ls'
)";
  const auto store = kvstorage::Store::open(backend);
  const TerminalState state = QuickSettings::read(&store);
  REQUIRE(state.groups.size() == 1U);
  CHECK(state.groups[0].commands.empty());
  CHECK(state.nextId == 4U);
}

TEST_CASE(
    "QuickSettings: a bad color is blue, and a bad or repeated id is new") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["terminal.quick"] = R"(version = 1
open = [1, 7]
[[groups]]
id = 1
name = 'a'
color = 'purple-ish'
[[groups]]
id = 1
name = 'b'
color = 'red'
[[groups]]
name = 'c'
)";
  const auto store = kvstorage::Store::open(backend);
  const TerminalState state = QuickSettings::read(&store);
  REQUIRE(state.groups.size() == 3U);
  CHECK(state.groups[0].color == ui::MARK_COLOR_BLUE);
  CHECK(state.groups[1].id != state.groups[0].id);
  CHECK(state.groups[2].id != state.groups[1].id);
  CHECK(state.groups[2].id != state.groups[0].id);
  // An open tab of a group that is not there is dropped.
  CHECK(state.openGroups == std::vector<uint32_t>{1U});
}

TEST_CASE("QuickSettings: an empty store gives no groups") {
  kvstorage::MemoryKvBackend backend;
  const auto store = kvstorage::Store::open(backend);
  const TerminalState state = QuickSettings::read(&store);
  CHECK(state.groups.empty());
  CHECK(state.openGroups.empty());
  CHECK(state.nextId == 1U);
  CHECK(QuickSettings::read(nullptr).groups.empty());
}

TEST_CASE("QuickSettings: a section that does not parse is empty") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["terminal.quick"] = "this is [ not toml";
  const auto store = kvstorage::Store::open(backend);
  CHECK(QuickSettings::read(&store).groups.empty());
}

TEST_CASE("QuickSettings: the names of the colors") {
  CHECK(QuickSettings::colorName(ui::MARK_COLOR_TEAL) == "teal");
  CHECK(QuickSettings::colorName(ui::MARK_COLOR_BROWN) == "brown");
}

}  // namespace iv::terminal
