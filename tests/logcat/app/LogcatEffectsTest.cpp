#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "kvstorage/MemoryKvBackend.h"

namespace iv::logcat {
namespace {

// An engine that takes every request and has no events.
class QuietEngine final : public Engine {
 public:
  std::expected<void, RequestError> post(Request) override { return {}; }
  std::vector<Event> drain() override { return {}; }
};

class QuietHost final : public Host {
 public:
  void chooseFiles(FilesDone) override {}
  void setClipboard(const std::string& i_text) override { clipboard = i_text; }
  bool openWindow(const std::string& i_ticket) override {
    tickets.push_back(i_ticket);
    return opens;
  }

  std::string clipboard;
  std::vector<std::string> tickets;
  bool opens = true;
};

// What LogcatEffects needs, with the store of a memory backend.
class Fixture {
 public:
  Fixture() : m_store(kvstorage::Store::open(m_backend)) {}

  void run(const Cmd& i_cmd, LogcatEffects& o_effects) {
    o_effects.run(i_cmd, mvu::Dispatch<AppMsg>([](const AppMsg&) {}));
  }

  // The messages that the command sends back.
  std::vector<AppMsg> sent(const Cmd& i_cmd, LogcatEffects& o_effects) {
    std::vector<AppMsg> msgs;
    o_effects.run(i_cmd, mvu::Dispatch<AppMsg>([&msgs](const AppMsg& i_msg) {
                    msgs.push_back(i_msg);
                  }));
    return msgs;
  }

  LogcatEffects withStore() {
    return LogcatEffects(m_engine, m_host, m_volumes, nullptr, nullptr,
                         &m_store);
  }
  LogcatEffects withoutStore() {
    return LogcatEffects(m_engine, m_host, m_volumes);
  }

  kvstorage::MemoryKvBackend& backend() { return m_backend; }
  kvstorage::Store& store() { return m_store; }
  QuietHost& host() { return m_host; }

 private:
  kvstorage::MemoryKvBackend m_backend;
  kvstorage::Store m_store;
  QuietEngine m_engine;
  QuietHost m_host;
  Volumes m_volumes;
};

TEST_CASE("LogcatEffects: PutSetting sets the value in the store") {
  Fixture fixture;
  LogcatEffects effects = fixture.withStore();
  fixture.run(PutSetting{{"logcat.ui", "wrapLines"}, true}, effects);
  fixture.run(PutSetting{{"logcat.ui", "widths"},
                         kvstorage::List{int64_t{10}, int64_t{20}}},
              effects);
  CHECK(fixture.store().get({"logcat.ui", "wrapLines"}) ==
        kvstorage::Value{true});
  CHECK(fixture.store().get({"logcat.ui", "widths"}) ==
        kvstorage::Value{kvstorage::List{int64_t{10}, int64_t{20}}});
  fixture.store().flush();
  CHECK(fixture.backend().texts["logcat.ui"] ==
        "wrapLines = true\nwidths = [ 10, 20 ]\n");
}

TEST_CASE("LogcatEffects: RemoveSetting removes the key from the store") {
  Fixture fixture;
  LogcatEffects effects = fixture.withStore();
  fixture.run(PutSetting{{"logcat.ui", "a"}, int64_t{1}}, effects);
  fixture.run(PutSetting{{"logcat.ui", "b"}, int64_t{2}}, effects);
  fixture.run(RemoveSetting{{"logcat.ui", "a"}}, effects);
  CHECK_FALSE(fixture.store().get({"logcat.ui", "a"}).has_value());
  CHECK(fixture.store().get({"logcat.ui", "b"}) ==
        kvstorage::Value{int64_t{2}});
}

TEST_CASE("LogcatEffects: a setting that the store refuses changes nothing") {
  Fixture fixture;
  LogcatEffects effects = fixture.withStore();
  fixture.run(PutSetting{{"logcat.ui", "version"}, int64_t{9}}, effects);
  fixture.run(PutSetting{{"Bad Section", "a"}, true}, effects);
  CHECK(fixture.store().section("logcat.ui") == nullptr);
  CHECK(fixture.store().section("Bad Section") == nullptr);
}

TEST_CASE(
    "LogcatEffects: with no store, the commands about settings are dropped") {
  Fixture fixture;
  LogcatEffects effects = fixture.withoutStore();
  fixture.run(PutSetting{{"logcat.ui", "wrapLines"}, true}, effects);
  fixture.run(RemoveSetting{{"logcat.ui", "wrapLines"}}, effects);
  CHECK(fixture.store().section("logcat.ui") == nullptr);
  fixture.store().flush();
  CHECK(fixture.backend().saves == 0);
}

TEST_CASE("LogcatEffects: OpenWindow gives the ticket to the host") {
  Fixture fixture;
  LogcatEffects effects = fixture.withoutStore();
  CHECK(fixture.sent(OpenWindow{"v=1"}, effects).empty());
  CHECK(fixture.host().tickets == std::vector<std::string>{"v=1"});

  fixture.host().opens = false;
  const std::vector<AppMsg> msgs = fixture.sent(OpenWindow{"v=1"}, effects);
  REQUIRE(msgs.size() == 1U);
  CHECK(std::holds_alternative<NewWindowFailed>(msgs.front()));
}

TEST_CASE("LogcatEffects: PutVersion sets the version of the section") {
  Fixture fixture;
  LogcatEffects effects = fixture.withStore();
  fixture.run(PutSetting{{"logcat.filters", "a"}, true}, effects);
  fixture.run(PutVersion{"logcat.filters", 1}, effects);
  REQUIRE(fixture.store().section("logcat.filters") != nullptr);
  CHECK(fixture.store().section("logcat.filters")->version() == 1);
  LogcatEffects none = fixture.withoutStore();
  fixture.run(PutVersion{"logcat.other", 1}, none);
  CHECK(fixture.store().section("logcat.other") == nullptr);
}

}  // namespace

}  // namespace iv::logcat
