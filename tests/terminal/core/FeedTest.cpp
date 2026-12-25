#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <vector>

#include "iv/terminal/core/Feed.h"

namespace iv::terminal {
namespace {

std::vector<std::byte> bytes(const std::string& i_text) {
  std::vector<std::byte> out;
  for (const char letter : i_text) {
    out.push_back(static_cast<std::byte>(letter));
  }
  return out;
}

}  // namespace

TEST_CASE("Feed: bytes and notes come out in the order they came in") {
  Feed feed(100U);
  CHECK_FALSE(feed.waiting());
  CHECK(feed.push(1U, bytes("ab")).accepted);
  feed.note(1U, "ended", false);
  CHECK(feed.push(1U, bytes("c")).accepted);
  CHECK(feed.waiting());
  const auto pieces = feed.take(100U);
  REQUIRE(pieces.size() == 3U);
  CHECK(pieces[0].kind == PIECE_KIND_BYTES);
  CHECK(pieces[1].kind == PIECE_KIND_NOTE);
  CHECK(pieces[1].text == "ended");
  CHECK(pieces[2].bytes == bytes("c"));
  CHECK_FALSE(feed.waiting());
}

TEST_CASE("Feed: a push says whether the feed was empty before it") {
  Feed feed(100U);
  CHECK(feed.push(1U, bytes("a")).wasEmpty);
  CHECK_FALSE(feed.push(1U, bytes("b")).wasEmpty);
  feed.take(100U);
  CHECK(feed.push(1U, bytes("c")).wasEmpty);
}

TEST_CASE("Feed: reset drops what waits, and older pushes after it") {
  Feed feed(100U);
  CHECK(feed.push(1U, bytes("old")).accepted);
  feed.reset(2U);
  CHECK_FALSE(feed.push(1U, bytes("late")).accepted);
  feed.note(1U, "late note", false);
  CHECK(feed.push(2U, bytes("new")).accepted);
  const auto pieces = feed.take(100U);
  REQUIRE(pieces.size() == 2U);
  CHECK(pieces[0].kind == PIECE_KIND_RESET);
  CHECK(pieces[1].bytes == bytes("new"));
}

TEST_CASE("Feed: take stops at its limit, and gives the first piece anyway") {
  Feed feed(100U);
  feed.push(1U, bytes("aaaa"));
  feed.push(1U, bytes("bbbb"));
  feed.push(1U, bytes("cccc"));
  CHECK(feed.take(8U).size() == 2U);
  CHECK(feed.waiting());
  CHECK(feed.take(1U).size() == 1U);
  CHECK_FALSE(feed.waiting());
}

TEST_CASE("Feed: a push beyond the limit is taken, and says the feed is full") {
  Feed feed(4U);
  CHECK_FALSE(feed.push(1U, bytes("abc")).full);
  const PushResult pushed = feed.push(1U, bytes("defgh"));
  CHECK(pushed.accepted);
  CHECK(pushed.full);
  const auto pieces = feed.take(100U);
  REQUIRE(pieces.size() == 2U);
  CHECK(pieces[1].bytes == bytes("defgh"));
}

TEST_CASE("Feed: full and room are told once each, in turn") {
  Feed feed(4U);
  std::vector<bool> told;
  feed.onFill([&told](const bool i_full) { told.push_back(i_full); });
  feed.push(1U, bytes("ab"));
  feed.take(100U);
  CHECK(told.empty());  // it was never full

  REQUIRE(feed.push(1U, bytes("abcd")).full);
  REQUIRE(feed.push(1U, bytes("efgh")).full);
  CHECK(told == std::vector<bool>{true});
  feed.take(1U);  // still full
  CHECK(told == std::vector<bool>{true});
  feed.take(1U);
  CHECK(told == std::vector<bool>{true, false});
  feed.take(1U);
  CHECK(told == std::vector<bool>{true, false});
}

TEST_CASE("Feed: a reset of a full feed tells of room") {
  Feed feed(2U);
  std::vector<bool> told;
  feed.onFill([&told](const bool i_full) { told.push_back(i_full); });
  REQUIRE(feed.push(1U, bytes("ab")).full);
  feed.reset(2U);
  CHECK(told == std::vector<bool>{true, false});
  CHECK_FALSE(feed.push(1U, bytes("cd")).accepted);
}

TEST_CASE("Feed: after close, pushes fail") {
  Feed feed(2U);
  REQUIRE(feed.push(1U, bytes("ab")).accepted);
  feed.close();
  const PushResult pushed = feed.push(1U, bytes("e"));
  CHECK_FALSE(pushed.accepted);
  CHECK_FALSE(pushed.full);
}

}  // namespace iv::terminal
