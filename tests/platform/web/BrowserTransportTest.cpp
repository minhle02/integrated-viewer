#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "iv/platform/BrowserTransport.h"

// In FakeAdbHost.js.
extern "C" {
void ivTestAddAdbHost(const uint32_t i_lines);
void ivTestRefuseAdb(const char* i_reason);
int32_t ivTestOpenAdbCount();
}

namespace iv::platform {
namespace {

constexpr std::chrono::milliseconds SHORT{20};
constexpr std::chrono::milliseconds LONG{10000};
// When the fake host takes what is written as "slow". In FakeAdbHost.js.
constexpr std::chrono::milliseconds TAKEN_AFTER{500};

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

bool send(adb::Stream& o_stream, const std::string_view i_text) {
  return o_stream.write(std::as_bytes(std::span(i_text))).has_value();
}

// The streams are closed by the main thread, in its own time.
bool allClose() {
  const auto deadline = std::chrono::steady_clock::now() + LONG;
  while (ivTestOpenAdbCount() != 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(SHORT);
  }
  return ivTestOpenAdbCount() == 0;
}

TEST_CASE("BrowserTransport knows whether the page offers devices") {
  CHECK_FALSE(BrowserTransport::isOffered());

  ivTestAddAdbHost(0U);

  CHECK(BrowserTransport::isOffered());
}

TEST_CASE(
    "BrowserTransport carries bytes both ways until the other side ends") {
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{});
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  std::array<std::byte, 64U> buffer{};

  const auto nothing = (*stream)->read(buffer, SHORT);
  REQUIRE(nothing.has_value());
  CHECK(nothing->state == base::READ_STATE_TIMEOUT);

  REQUIRE(send(**stream, "echo:hello"));
  const auto reply = (*stream)->read(buffer, LONG);
  REQUIRE(reply.has_value());
  REQUIRE(reply->state == base::READ_STATE_DATA);
  CHECK(textOf(std::span(buffer).first(reply->size)) == "hello");

  REQUIRE(send(**stream, "end"));
  const auto end = (*stream)->read(buffer, LONG);
  REQUIRE(end.has_value());
  CHECK(end->state == base::READ_STATE_END);

  stream->reset();
  CHECK(allClose());
}

TEST_CASE("BrowserTransport keeps what did not fit for the next read") {
  constexpr size_t SIZE = 100000U;
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{});
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  REQUIRE(send(**stream, "big:100000"));

  std::vector<std::byte> buffer(4096U);
  size_t taken = 0U;
  size_t wrong = 0U;
  while (taken < SIZE) {
    const auto result = (*stream)->read(buffer, LONG);
    REQUIRE(result.has_value());
    REQUIRE(result->state == base::READ_STATE_DATA);
    for (size_t index = 0U; index < result->size; ++index, ++taken) {
      wrong += static_cast<size_t>(buffer[index]) != taken % 251U ? 1U : 0U;
    }
  }

  CHECK(taken == SIZE);
  CHECK(wrong == 0U);
}

TEST_CASE("BrowserTransport wakes a read that is cancelled") {
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{});
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  std::array<std::byte, 64U> buffer{};

  std::jthread canceller([&stream] {
    std::this_thread::sleep_for(SHORT);
    (*stream)->cancel();
  });
  const auto woken = (*stream)->read(buffer, LONG);
  canceller.join();
  const auto after = (*stream)->read(buffer, LONG);

  REQUIRE(woken.has_value());
  CHECK(woken->state == base::READ_STATE_END);
  REQUIRE(after.has_value());
  CHECK(after->state == base::READ_STATE_END);
  CHECK_FALSE(send(**stream, "echo:late"));
  CHECK(allClose());
}

TEST_CASE("BrowserTransport gives up a write that the host is slow to take") {
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{.write = SHORT});
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  std::array<std::byte, 64U> buffer{};

  const std::string_view slow = "slow";
  const auto written = (*stream)->write(std::as_bytes(std::span(slow)));

  REQUIRE_FALSE(written.has_value());
  CHECK(written.error().message == "the host did not take the data in time");
  CHECK(allClose());  // by the page, as the stream is still here
  const auto after = (*stream)->read(buffer, LONG);
  REQUIRE(after.has_value());
  CHECK(after->state == base::READ_STATE_END);

  // The host takes it after all, which must not answer the call again.
  std::this_thread::sleep_for(TAKEN_AFTER * 2);
  auto next = transport.open();
  REQUIRE(next.has_value());
  CHECK(send(**next, "echo:still well"));
}

TEST_CASE("BrowserTransport wakes a write that is cancelled") {
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{.write = LONG});
  auto stream = transport.open();
  REQUIRE(stream.has_value());

  std::jthread canceller([&stream] {
    std::this_thread::sleep_for(SHORT);
    (*stream)->cancel();
  });
  const auto started = std::chrono::steady_clock::now();
  const bool taken = send(**stream, "slow");
  const auto waited = std::chrono::steady_clock::now() - started;
  canceller.join();

  CHECK_FALSE(taken);
  CHECK(waited < TAKEN_AFTER);  // before the host took it
  CHECK(allClose());
}

TEST_CASE("BrowserTransport passes on the host's reasons") {
  ivTestAddAdbHost(0U);
  BrowserTransport transport(BrowserTimes{});
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  std::array<std::byte, 64U> buffer{};

  REQUIRE(send(**stream, "break"));
  const auto lost = (*stream)->read(buffer, LONG);
  REQUIRE_FALSE(lost.has_value());
  CHECK(lost.error().message == "the connection to the host was lost");

  ivTestRefuseAdb("cannot reach the host");
  const auto refused = transport.open();
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error().message == "cannot reach the host");
}

}  // namespace
}  // namespace iv::platform
