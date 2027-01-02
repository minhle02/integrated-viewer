#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/scrcpy/mirror/MirrorSwitch.h"

namespace iv::scrcpy {
namespace {

// Writes its calls into a log that two of them share.
class FakeMirror final : public Mirror {
 public:
  FakeMirror(std::string i_name, std::vector<std::string>& o_log)
      : m_name(std::move(i_name)), m_log(o_log) {}

  void start(const MirrorRequest& i_request) override {
    m_log.push_back(m_name + " start " + std::to_string(i_request.ticket));
  }
  void stop() override { m_log.push_back(m_name + " stop"); }
  void send(ControlMessage /*i_message*/) override {
    m_log.push_back(m_name + " send");
  }
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override {
    m_log.push_back(m_name + " list " + i_serial + " " +
                    std::to_string(i_ticket));
  }
  std::vector<MirrorEvent> drain() override {
    return std::exchange(events, {});
  }

  std::vector<MirrorEvent> events;

 private:
  std::string m_name;
  std::vector<std::string>& m_log;
};

MirrorRequest requestOf(const uint64_t i_ticket) {
  MirrorRequest out;
  out.serial = "R1";
  out.ticket = i_ticket;
  return out;
}

using Log = std::vector<std::string>;

TEST_CASE("MirrorSwitch gives each call to the source that is picked") {
  Log log;
  FakeMirror builtIn("own", log);
  FakeMirror shared("shared", log);
  bool usesShared = false;
  MirrorSwitch mirror(
      builtIn, &shared, [&usesShared] { return usesShared; }, [] {});

  mirror.listDisplays("R1", 1U);
  mirror.start(requestOf(2U));
  mirror.send(BackOrScreenOn{});
  mirror.stop();
  usesShared = true;
  mirror.listDisplays("R1", 3U);
  mirror.start(requestOf(4U));
  mirror.send(BackOrScreenOn{});

  CHECK(log == Log{"own list R1 1", "own start 2", "own send", "own stop",
                   "shared list R1 3", "shared start 4", "shared send"});
}

TEST_CASE("MirrorSwitch keeps a mirror that runs on its source") {
  Log log;
  FakeMirror builtIn("own", log);
  FakeMirror shared("shared", log);
  bool usesShared = false;
  MirrorSwitch mirror(
      builtIn, &shared, [&usesShared] { return usesShared; }, [] {});
  mirror.start(requestOf(1U));
  usesShared = true;

  SECTION("its input and its stop go there") {
    mirror.send(BackOrScreenOn{});
    mirror.stop();
    CHECK(log == Log{"own start 1", "own send", "own stop"});
  }
  SECTION("a new start ends it first") {
    mirror.start(requestOf(2U));
    CHECK(log == Log{"own start 1", "own stop", "shared start 2"});
  }
}

TEST_CASE("MirrorSwitch sends nothing while no mirror runs") {
  Log log;
  FakeMirror builtIn("own", log);
  MirrorSwitch mirror(builtIn, nullptr, [] { return false; }, [] {});
  mirror.send(BackOrScreenOn{});
  mirror.stop();
  CHECK(log.empty());
}

TEST_CASE("MirrorSwitch gives the events of both") {
  Log log;
  FakeMirror builtIn("own", log);
  FakeMirror shared("shared", log);
  MirrorSwitch mirror(builtIn, &shared, [] { return true; }, [] {});
  builtIn.events.emplace_back(Stopped{1U, {}});
  shared.events.emplace_back(Started{2U, "Tab", 8U, 6U});

  const std::vector<MirrorEvent> events = mirror.drain();

  REQUIRE(events.size() == 2U);
  CHECK(std::holds_alternative<Stopped>(events[0]));
  CHECK(std::holds_alternative<Started>(events[1]));
  CHECK(mirror.drain().empty());
}

TEST_CASE("MirrorSwitch fails where the picked source is missing") {
  Log log;
  FakeMirror builtIn("own", log);
  uint32_t woken = 0U;
  MirrorSwitch mirror(
      builtIn, nullptr, [] { return true; }, [&woken] { ++woken; });
  mirror.start(requestOf(7U));
  mirror.listDisplays("R1", 8U);

  const std::vector<MirrorEvent> events = mirror.drain();

  REQUIRE(events.size() == 2U);
  const auto& stopped = std::get<Stopped>(events[0]);
  CHECK(stopped.ticket == 7U);
  REQUIRE(stopped.error.has_value());
  CHECK(stopped.error->message == "The mirror source is missing.");
  const auto& listed = std::get<DisplaysListed>(events[1]);
  CHECK(listed.ticket == 8U);
  CHECK(listed.error.has_value());
  CHECK(woken == 2U);
  // It never falls back to the scrcpy of the app.
  CHECK(log.empty());
}

TEST_CASE("MirrorSwitch: a shared mirror that cannot start says why") {
  Log log;
  FakeMirror builtIn("own", log);
  FakeMirror shared("shared", log);
  std::optional<std::string> fault = "no helper";
  MirrorSwitch mirror(
      builtIn, &shared, [] { return true; }, [] {}, [&fault] { return fault; });
  mirror.start(requestOf(1U));
  mirror.listDisplays("R1", 2U);
  CHECK(log.empty());
  const auto events = mirror.drain();
  REQUIRE(events.size() == 2U);
  const auto* const stopped = std::get_if<Stopped>(&events[0]);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->error.value_or(base::Error{}).message == "no helper");
  CHECK(std::get<DisplaysListed>(events[1]).error.has_value());
  fault.reset();
  mirror.start(requestOf(3U));
  CHECK(log == Log{"shared start 3"});
}

}  // namespace
}  // namespace iv::scrcpy
