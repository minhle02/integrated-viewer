#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/bridge/EngineSwitch.h"
#include "iv/ports/FileRefs.h"

namespace iv::bridge {
namespace {

// An engine that keeps what it is asked, and gives the events of the test.
class FakeEngine final : public logcat::Engine {
 public:
  std::expected<void, logcat::RequestError> post(
      logcat::Request i_request) override {
    if (isLost) {
      return std::unexpected(logcat::RequestError{
          std::nullopt, {base::ERROR_CODE_IO, "it is closed"}});
    }
    posted.push_back(std::move(i_request));
    return {};
  }
  std::vector<logcat::Event> drain() override {
    return std::exchange(events, {});
  }

  std::vector<logcat::Request> posted;
  std::vector<logcat::Event> events;
  bool isLost = false;
};

struct Rig {
  FakeEngine local;
  FakeEngine remote;
  uint32_t wakes = 0U;
  EngineSwitch engines{local, [this] { ++wakes; }};
};

logcat::OpenFiles filesOf(const ports::VolumeId i_volume) {
  return {ports::FileRefs::of(i_volume, {"a.log"})};
}

logcat::SetLayer layerOf(const logcat::Layer i_layer, const std::string& i_tag,
                         const logcat::FilterId i_id) {
  logcat::Filter filter;
  filter.id = i_id;
  filter.when.tag = logcat::TextMatch{.pattern = i_tag};
  return {i_layer, {filter}, logcat::LAYER_EXTENT_ALL};
}

template <class Type>
bool isOne(const logcat::Request& i_request) {
  return std::holds_alternative<Type>(i_request);
}

logcat::EngineError errorOf(const std::vector<logcat::Event>& i_events) {
  REQUIRE(i_events.size() == 1U);
  REQUIRE(std::holds_alternative<logcat::EngineError>(i_events[0]));
  return std::get<logcat::EngineError>(i_events[0]);
}

logcat::ScanDone scanOf(const logcat::Event& i_event) {
  REQUIRE(std::holds_alternative<logcat::ScanDone>(i_event));
  return std::get<logcat::ScanDone>(i_event);
}

TEST_CASE("EngineSwitch: the volume of the files chooses the engine") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  CHECK(rig.local.posted.size() == 1U);
  CHECK(rig.remote.posted.empty());

  // The engine before closes what it has open.
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.local.posted.size() == 2U);
  CHECK(isOne<logcat::CloseSession>(rig.local.posted[1]));
  REQUIRE(rig.remote.posted.size() == 1U);
  CHECK(isOne<logcat::OpenFiles>(rig.remote.posted[0]));

  // What is not an open goes to the engine that reads.
  REQUIRE(rig.engines.post(logcat::FetchRows{uint64_t{0}, 5U}));
  CHECK(rig.remote.posted.size() == 2U);

  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_CAPTURES)));
  REQUIRE(rig.remote.posted.size() == 3U);
  CHECK(isOne<logcat::CloseSession>(rig.remote.posted[2]));
  REQUIRE(rig.local.posted.size() == 3U);
  CHECK(isOne<logcat::OpenFiles>(rig.local.posted[2]));
}

TEST_CASE("EngineSwitch: a close is of the local engine, and frees the other") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.engines.post(logcat::CloseSession{}));
  REQUIRE(rig.remote.posted.size() == 2U);
  CHECK(isOne<logcat::CloseSession>(rig.remote.posted[1]));
  // Closed as the remote one took over, and once for the app.
  REQUIRE(rig.local.posted.size() == 2U);

  // Loads 1 and 2 of the app were those, and the local engine had 2 too.
  rig.local.events = {logcat::LoadFinished{2U}};
  const auto events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::get<logcat::LoadFinished>(events[0]).run == 2U);
}

TEST_CASE("EngineSwitch: events have the numbers that the app counts") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));  // load 3

  // The late events of the local engine go.
  rig.local.events = {logcat::LoadFinished{2U}, logcat::LoadFinished{3U}};
  rig.remote.events = {logcat::LoadProgress{.run = 1U, .lineCount = 7U},
                       logcat::LoadFinished{1U}};
  auto events = rig.engines.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::get<logcat::LoadProgress>(events[0]).run == 3U);
  CHECK(std::get<logcat::LoadProgress>(events[0]).lineCount == 7U);
  CHECK(std::get<logcat::LoadFinished>(events[1]).run == 3U);

  // Of two loads of one engine, those of the first go.
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));  // load 4
  rig.remote.events = {logcat::LoadFinished{1U}, logcat::LoadFinished{2U}};
  events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::get<logcat::LoadFinished>(events[0]).run == 4U);
}

TEST_CASE("EngineSwitch: the filters go along, a search and a time do not") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_FILTERS, "old", 1U)));
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_FILTERS, "new", 2U)));
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_QUICK, "quick", 3U)));
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_SEARCH, "search", 4U)));
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_TIME, "time", 5U)));

  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.remote.posted.size() == 3U);
  REQUIRE(isOne<logcat::SetLayer>(rig.remote.posted[0]));
  REQUIRE(isOne<logcat::SetLayer>(rig.remote.posted[1]));
  CHECK(std::get<logcat::SetLayer>(rig.remote.posted[0]).filters[0].id == 2U);
  CHECK(std::get<logcat::SetLayer>(rig.remote.posted[1]).filters[0].id == 3U);
  CHECK(isOne<logcat::OpenFiles>(rig.remote.posted[2]));
}

TEST_CASE("EngineSwitch: files of a host do not open together with others") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  const auto posted = rig.engines.post(logcat::OpenFiles{
      {{ports::VOLUME_ID_HOST, "a.log"}, {ports::VOLUME_ID_FILES, "b.log"}}});
  REQUIRE_FALSE(posted.has_value());
  CHECK(posted.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(rig.local.posted.empty());
  CHECK(rig.remote.posted.empty());
}

TEST_CASE("EngineSwitch: files of a host with no remote engine are an error") {
  Rig rig;
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  CHECK(errorOf(rig.engines.drain()).run == 2U);
  CHECK(rig.wakes == 1U);
  REQUIRE(rig.local.posted.size() == 2U);
  CHECK(isOne<logcat::CloseSession>(rig.local.posted[1]));
}

TEST_CASE("EngineSwitch: an engine that goes is told of, and refuses nothing") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.engines.post(logcat::CountLinesByTag{.ticket = 8U}));
  rig.engines.removeRemote(rig.remote, "the server went away");

  auto events = rig.engines.drain();
  REQUIRE(events.size() == 2U);
  CHECK(scanOf(events[0]).ticket == 8U);
  CHECK(scanOf(events[0]).error.has_value());
  CHECK(std::get<logcat::EngineError>(events[1]).run == 1U);
  CHECK(std::get<logcat::EngineError>(events[1]).error.message ==
        "the server went away");

  // Taken, with no engine to answer. A scan has an answer always.
  const size_t before = rig.remote.posted.size();
  REQUIRE(rig.engines.post(logcat::FetchRows{uint64_t{0}, 5U}));
  REQUIRE(rig.engines.post(layerOf(logcat::LAYER_QUICK, "later", 9U)));
  REQUIRE(rig.engines.post(logcat::CountLinesByTag{.ticket = 9U}));
  CHECK(rig.remote.posted.size() == before);
  events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(scanOf(events[0]).ticket == 9U);

  // A new one goes on, with the filters set meanwhile.
  FakeEngine next;
  rig.engines.setRemote(next);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(next.posted.size() == 2U);
  CHECK(std::get<logcat::SetLayer>(next.posted[0]).filters[0].id == 9U);
  next.events = {logcat::LoadFinished{1U}};
  events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::get<logcat::LoadFinished>(events[0]).run == 2U);
}

TEST_CASE("EngineSwitch: what an engine gave before it goes still counts") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  rig.remote.events = {logcat::LoadFinished{1U}};
  rig.engines.removeRemote(rig.remote, "gone");
  const auto events = rig.engines.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::get<logcat::LoadFinished>(events[0]).run == 2U);
  CHECK(std::get<logcat::EngineError>(events[1]).error.message == "gone");
}

TEST_CASE("EngineSwitch: an engine that reads nothing goes without a word") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_FILES)));
  rig.engines.removeRemote(rig.remote, "gone");
  CHECK(rig.engines.drain().empty());
  CHECK(rig.wakes == 0U);
}

TEST_CASE("EngineSwitch: a lost connection is an event, not a refusal") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  REQUIRE(rig.engines.post(logcat::CountLinesByTag{.ticket = 3U}));
  rig.remote.isLost = true;
  REQUIRE(rig.engines.post(logcat::FetchRows{uint64_t{0}, 5U}));
  const auto events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(scanOf(events[0]).ticket == 3U);

  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  CHECK(errorOf(rig.engines.drain()).run == 2U);
}

TEST_CASE("EngineSwitch: a scan that another log replaces has an answer") {
  Rig rig;
  rig.engines.setRemote(rig.remote);
  REQUIRE(rig.engines.post(logcat::CountLinesByTag{.ticket = 1U}));
  REQUIRE(rig.engines.post(logcat::CountLinesByTag{.ticket = 2U}));
  logcat::ScanDone done;
  done.ticket = 1U;
  rig.local.events.emplace_back(done);
  CHECK(rig.engines.drain().size() == 1U);

  // Only the one that still waits.
  REQUIRE(rig.engines.post(filesOf(ports::VOLUME_ID_HOST)));
  const auto events = rig.engines.drain();
  REQUIRE(events.size() == 1U);
  CHECK(scanOf(events[0]).ticket == 2U);
  CHECK(scanOf(events[0]).error.has_value());
}

}  // namespace
}  // namespace iv::bridge
