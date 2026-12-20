#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "iv/terminal/core/QuickCommands.h"

namespace iv::terminal {

TEST_CASE("QuickCommands: a group is added with a trimmed name") {
  std::vector<QuickGroup> groups;
  uint32_t nextId = 1U;
  CHECK(
      QuickCommands::addGroup(groups, nextId, "  files ", ui::MARK_COLOR_TEAL));
  REQUIRE(groups.size() == 1U);
  CHECK(groups[0].name == "files");
  CHECK(groups[0].id == 1U);
  CHECK(groups[0].color == ui::MARK_COLOR_TEAL);
  CHECK(nextId == 2U);
}

TEST_CASE("QuickCommands: an empty name is not added") {
  std::vector<QuickGroup> groups;
  uint32_t nextId = 1U;
  CHECK_FALSE(
      QuickCommands::addGroup(groups, nextId, "  ", ui::MARK_COLOR_RED));
  CHECK(groups.empty());
  CHECK(nextId == 1U);
  CHECK(QuickCommands::addGroup(groups, nextId, "g", ui::MARK_COLOR_RED));
  CHECK_FALSE(QuickCommands::addCommand(groups, nextId, 1U, {0U, "", "ls"}));
  CHECK_FALSE(QuickCommands::changeGroup(groups, 1U, "", ui::MARK_COLOR_RED));
  CHECK(groups[0].name == "g");
}

TEST_CASE("QuickCommands: a command is added, changed and removed") {
  std::vector<QuickGroup> groups;
  uint32_t nextId = 1U;
  QuickCommands::addGroup(groups, nextId, "g", ui::MARK_COLOR_RED);
  CHECK(QuickCommands::addCommand(groups, nextId, 1U, {0U, "list", "ls"}));
  REQUIRE(groups[0].commands.size() == 1U);
  const uint32_t id = groups[0].commands[0].id;
  CHECK(QuickCommands::changeCommand(groups, {1U, id},
                                     {0U, "list all", "ls -la"}));
  CHECK(QuickCommands::find(groups, {1U, id})->command == "ls -la");
  CHECK(QuickCommands::find(groups, {1U, id})->label == "list all");
  CHECK_FALSE(QuickCommands::changeCommand(groups, {1U, 99U}, {0U, "x", "y"}));
  CHECK(QuickCommands::removeCommand(groups, {1U, id}));
  CHECK_FALSE(QuickCommands::removeCommand(groups, {1U, id}));
  CHECK(QuickCommands::find(groups, {1U, id}) == nullptr);
}

TEST_CASE("QuickCommands: a group is changed and removed") {
  std::vector<QuickGroup> groups;
  uint32_t nextId = 1U;
  QuickCommands::addGroup(groups, nextId, "g", ui::MARK_COLOR_RED);
  CHECK(QuickCommands::changeGroup(groups, 1U, "h", ui::MARK_COLOR_BLUE));
  CHECK(groups[0].name == "h");
  CHECK(groups[0].color == ui::MARK_COLOR_BLUE);
  CHECK_FALSE(QuickCommands::removeGroup(groups, 7U));
  CHECK(QuickCommands::removeGroup(groups, 1U));
  CHECK(groups.empty());
}

TEST_CASE("QuickCommands: a command is typed line by line, with Enter") {
  CHECK(QuickCommands::typed("ls") == "ls\r");
  CHECK(QuickCommands::typed("echo one\nls") == "echo one\rls\r");
  CHECK(QuickCommands::typed("cd /tmp\nls -la\n") == "cd /tmp\rls -la\r");
  CHECK(QuickCommands::typed("a\r\nb") == "a\rb\r");
  CHECK(QuickCommands::typed("") == "\r");
}

TEST_CASE("QuickCommands: the next color is one that no group has") {
  std::vector<QuickGroup> groups;
  uint32_t nextId = 1U;
  CHECK(QuickCommands::nextFreeColor(groups) == ui::MARK_COLOR_RED);
  QuickCommands::addGroup(groups, nextId, "a", ui::MARK_COLOR_RED);
  QuickCommands::addGroup(groups, nextId, "b", ui::MARK_COLOR_ORANGE);
  CHECK(QuickCommands::nextFreeColor(groups) == ui::MARK_COLOR_YELLOW);
}

TEST_CASE("QuickCommands: the next id is past every id") {
  std::vector<QuickGroup> groups;
  CHECK(QuickCommands::nextIdAfter(groups) == 1U);
  groups.push_back({3U, "g", ui::MARK_COLOR_RED, {{9U, "a", "b"}}});
  CHECK(QuickCommands::nextIdAfter(groups) == 10U);
}

}  // namespace iv::terminal
