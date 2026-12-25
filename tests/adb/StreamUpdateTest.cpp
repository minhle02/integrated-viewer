#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/adb/StreamUpdate.h"
#include "iv/base/Error.h"

namespace iv::adb {
namespace {

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

// The message of the stream's error, or empty.
std::string messageOf(const StreamState& i_state) {
  return i_state.error ? i_state.error->message : std::string{};
}

TEST_CASE("StreamUpdate asks for each service, then gives the data") {
  StreamState state = StreamUpdate::start({"host:transport:abc", "shell:ls"});
  CHECK_FALSE(StreamUpdate::isOpen(state));

  const StreamStep first = StreamUpdate::opened(state);
  CHECK(textOf(first.send) == "0012host:transport:abc");
  CHECK_FALSE(first.opened);

  // The second request goes as soon as the first is answered.
  const StreamStep second = StreamUpdate::received(state, bytesOf("OKAY"));
  CHECK(textOf(second.send) == "0008shell:ls");
  CHECK_FALSE(second.opened);
  CHECK(second.data.empty());

  // The answer and the first data can come together.
  const StreamStep third = StreamUpdate::received(state, bytesOf("OKAYfile"));
  CHECK(third.send.empty());
  CHECK(third.opened);
  CHECK(textOf(third.data) == "file");
  CHECK(StreamUpdate::isOpen(state));

  const StreamStep more = StreamUpdate::received(state, bytesOf("OKAY"));
  CHECK(textOf(more.data) == "OKAY");  // data now, not an answer
  CHECK_FALSE(more.opened);
}

TEST_CASE("StreamUpdate takes answers cut anywhere") {
  StreamState state = StreamUpdate::start({"host:track-devices"});
  StreamUpdate::opened(state);

  CHECK_FALSE(StreamUpdate::received(state, bytesOf("OK")).opened);
  const StreamStep rest = StreamUpdate::received(state, bytesOf("AY0000"));

  CHECK(rest.opened);
  CHECK(textOf(rest.data) == "0000");
}

TEST_CASE("StreamUpdate ends with the reason of a refusal") {
  StreamState state = StreamUpdate::start({"host:transport:gone"});
  StreamUpdate::opened(state);

  const StreamStep step =
      StreamUpdate::received(state, bytesOf("FAIL000edevice offline"));

  CHECK(step.ended);
  REQUIRE(state.error.has_value());
  CHECK(messageOf(state).find("device offline") != std::string::npos);
  // Nothing more comes of it.
  CHECK_FALSE(StreamUpdate::received(state, bytesOf("OKAY")).opened);
  CHECK_FALSE(StreamUpdate::closed(state, std::nullopt).ended);
}

TEST_CASE("StreamUpdate makes a close before the service opens an error") {
  StreamState early = StreamUpdate::start({"host:transport:abc"});
  StreamUpdate::opened(early);
  CHECK(StreamUpdate::closed(early, std::nullopt).ended);
  REQUIRE(early.error.has_value());
  CHECK(messageOf(early) == "the adb server closed the connection");

  StreamState refused = StreamUpdate::start({"host:transport:abc"});
  const base::Error why{base::ERROR_CODE_IO, "connection refused"};
  CHECK(StreamUpdate::closed(refused, why).ended);
  REQUIRE(refused.error.has_value());
  CHECK(messageOf(refused) == "connection refused");

  StreamState open = StreamUpdate::start({"host:transport:abc"});
  StreamUpdate::opened(open);
  StreamUpdate::received(open, bytesOf("OKAY"));
  CHECK(StreamUpdate::closed(open, std::nullopt).ended);
  CHECK_FALSE(open.error.has_value());  // the service ended its data
}

TEST_CASE("StreamUpdate ignores a stream that its owner stopped") {
  StreamState state = StreamUpdate::start({"host:transport:abc"});
  StreamUpdate::opened(state);
  StreamUpdate::stop(state);

  CHECK_FALSE(StreamUpdate::received(state, bytesOf("OKAY")).opened);
  CHECK_FALSE(StreamUpdate::closed(state, std::nullopt).ended);
  CHECK_FALSE(state.error.has_value());
}

}  // namespace
}  // namespace iv::adb
