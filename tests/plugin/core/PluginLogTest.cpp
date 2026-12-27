#include <catch2/catch_test_macros.hpp>
#include <format>
#include <string>

#include "iv/plugin/core/PluginLog.h"

namespace iv::plugin {
namespace {

TEST_CASE("PluginLog: each line of a text is a line") {
  PluginLog log;
  log.add(PLUGIN_LOG_LEVEL_WARNING, "one\r\ntwo\nthree");
  REQUIRE(log.lines().size() == 3U);
  CHECK(log.lines()[0].text == "one");
  CHECK(log.lines()[1].text == "two");
  CHECK(log.lines()[2].text == "three");
  CHECK(log.lines()[2].level == PLUGIN_LOG_LEVEL_WARNING);
  CHECK(log.added() == 3U);
  log.add(PLUGIN_LOG_LEVEL_INFO, "");
  CHECK(log.lines().back().text.empty());
}

TEST_CASE("PluginLog: the oldest lines go after 500") {
  PluginLog log;
  for (size_t each = 0U; each < PluginLog::MOST_LINES + 3U; ++each) {
    log.add(PLUGIN_LOG_LEVEL_INFO, std::format("{}", each));
  }
  CHECK(log.lines().size() == PluginLog::MOST_LINES);
  CHECK(log.lines().front().text == "3");
  CHECK(log.added() == PluginLog::MOST_LINES + 3U);
}

TEST_CASE("PluginLog: a long line is cut, not in a character") {
  PluginLog log;
  log.add(PLUGIN_LOG_LEVEL_INFO, std::string(PluginLog::MOST_LINE_BYTES, 'a'));
  CHECK(log.lines().back().text.size() == PluginLog::MOST_LINE_BYTES);
  // "é" is 2 bytes: the cut must not split one.
  std::string accents;
  while (accents.size() < PluginLog::MOST_LINE_BYTES + 10U) {
    accents += "\xc3\xa9";
  }
  log.add(PLUGIN_LOG_LEVEL_INFO, accents);
  const std::string& cut = log.lines().back().text;
  CHECK(cut.size() <= PluginLog::MOST_LINE_BYTES);
  CHECK(cut.ends_with("\xe2\x80\xa6"));
  const std::string body = cut.substr(0U, cut.size() - 3U);
  CHECK(body.size() % 2U == 0U);
}

}  // namespace
}  // namespace iv::plugin
