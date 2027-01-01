#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "iv/bridge/RpcBridge.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/ports/ByteLink.h"
#include "iv/ports/FileRefs.h"

namespace iv::bridge {
namespace {

using logcat::Event;
using logcat::Wire;

// A link that keeps what it is asked to send.
class RecordingLink final : public ports::ByteLink {
 public:
  void send(const std::span<const std::byte> i_message) override {
    sent.emplace_back(i_message.begin(), i_message.end());
  }

  std::vector<std::vector<std::byte>> sent;
};

struct Rig {
  RecordingLink link;
  int wakes = 0;
  RpcBridge bridge{link, [this] { ++wakes; }};
};

TEST_CASE("RpcBridge: a request is checked, then sent as a message") {
  Rig rig;
  REQUIRE(rig.bridge
              .post(logcat::OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log"})})
              .has_value());
  REQUIRE(rig.link.sent.size() == 1U);
  const auto sent = Wire::decodeRequest(rig.link.sent[0]);
  REQUIRE(sent.has_value());
  const auto* const open = std::get_if<logcat::OpenFiles>(&sent.value());
  REQUIRE(open != nullptr);
  CHECK(open->files ==
        ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log"}));

  // Refused here, as an engine in this process would: nothing is sent.
  const auto wrong = rig.bridge.post(logcat::FetchRows{uint64_t{0}, 0U});
  REQUIRE_FALSE(wrong.has_value());
  CHECK(wrong.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(rig.link.sent.size() == 1U);
}

TEST_CASE("RpcBridge: received batches are drained in order, and wake") {
  Rig rig;
  CHECK(rig.bridge.drain().empty());
  rig.bridge.received(Wire::encode(
      std::vector<Event>{logcat::LoadProgress{1U, 0U, 1U, 10U, 20U, 3U},
                         logcat::LoadFinished{1U}}));
  rig.bridge.received(
      Wire::encode(std::vector<Event>{logcat::CacheChecking{2U, 0U, 1U}}));
  CHECK(rig.wakes == 2);

  const std::vector<Event> events = rig.bridge.drain();
  REQUIRE(events.size() == 3U);
  CHECK(std::holds_alternative<logcat::LoadProgress>(events[0]));
  CHECK(std::holds_alternative<logcat::LoadFinished>(events[1]));
  CHECK(std::get<logcat::CacheChecking>(events[2]).run == 2U);
  CHECK(rig.bridge.drain().empty());
}

TEST_CASE("RpcBridge: a request the host refused is an error of the load") {
  Rig rig;
  REQUIRE(rig.bridge.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"a.log"})}));
  REQUIRE(rig.bridge.post(logcat::CloseSession{}));
  REQUIRE(rig.bridge.post(logcat::FetchRows{uint64_t{0}, 5U}));
  rig.bridge.received(Wire::encode(logcat::RequestError{
      std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "too new"}}));

  const std::vector<Event> events = rig.bridge.drain();
  REQUIRE(events.size() == 1U);
  const auto* const error = std::get_if<logcat::EngineError>(&events[0]);
  REQUIRE(error != nullptr);
  CHECK(error->run == 2U);  // two requests started loads
  CHECK(error->error.message == "too new");
}

TEST_CASE("RpcBridge: a lost connection is told once, and refuses requests") {
  Rig rig;
  REQUIRE(rig.bridge.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"a.log"})}));
  CHECK_FALSE(rig.bridge.lostWhy());
  rig.bridge.closed("the host went away");
  rig.bridge.closed("again");
  CHECK(rig.bridge.lostWhy() == "the host went away");
  rig.bridge.received(
      Wire::encode(std::vector<Event>{logcat::LoadFinished{1U}}));

  const std::vector<Event> events = rig.bridge.drain();
  REQUIRE(events.size() == 1U);
  const auto* const error = std::get_if<logcat::EngineError>(&events[0]);
  REQUIRE(error != nullptr);
  CHECK(error->run == 1U);
  CHECK_FALSE(error->fileIndex.has_value());
  CHECK(error->error.message.find("the host went away") != std::string::npos);
  CHECK(rig.wakes == 1);

  CHECK_FALSE(rig.bridge.post(logcat::CloseSession{}).has_value());
  CHECK(rig.link.sent.size() == 1U);
}

TEST_CASE("RpcBridge: what is not a message ends the connection") {
  Rig rig;
  const std::vector<std::byte> garbage{std::byte{1}, std::byte{2}};
  rig.bridge.received(garbage);
  const std::vector<Event> events = rig.bridge.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::holds_alternative<logcat::EngineError>(events[0]));
  CHECK(rig.bridge.lostWhy().has_value());
  CHECK_FALSE(rig.bridge.post(logcat::CloseSession{}).has_value());
}

}  // namespace
}  // namespace iv::bridge
