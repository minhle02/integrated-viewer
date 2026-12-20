#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <string>
#include <thread>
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

TEST_CASE(
    "Feed: a push waits while the feed is full, and goes on after a take") {
  Feed feed(4U);
  REQUIRE(feed.push(1U, bytes("abcd")).accepted);
  std::atomic<bool> done = false;
  std::atomic<bool> accepted = false;
  std::thread pusher([&] {
    accepted = feed.push(1U, bytes("efgh")).accepted;
    done = true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  CHECK_FALSE(done.load());
  CHECK(feed.take(100U).size() == 1U);
  pusher.join();
  CHECK(done.load());
  CHECK(accepted.load());
  const auto rest = feed.take(100U);
  REQUIRE(rest.size() == 1U);
  CHECK(rest[0].bytes == bytes("efgh"));
}

TEST_CASE("Feed: a reset ends the wait of a push that is stuck") {
  Feed feed(2U);
  REQUIRE(feed.push(1U, bytes("ab")).accepted);
  std::atomic<bool> accepted = true;
  std::thread pusher([&] { accepted = feed.push(1U, bytes("cd")).accepted; });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  feed.reset(2U);
  pusher.join();
  CHECK_FALSE(accepted.load());
}

TEST_CASE("Feed: close ends the wait of a push, and later ones fail") {
  Feed feed(2U);
  REQUIRE(feed.push(1U, bytes("ab")).accepted);
  std::atomic<bool> accepted = true;
  std::thread pusher([&] { accepted = feed.push(1U, bytes("cd")).accepted; });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  feed.close();
  pusher.join();
  CHECK_FALSE(accepted.load());
  CHECK_FALSE(feed.push(1U, bytes("e")).accepted);
}

}  // namespace iv::terminal
