// The start of a fork window: its shell, and the check of the source capture,
// with a store of strings and a pool that runs a task at once.

#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "ForkStart.h"
#include "InlineExecutor.h"
#include "MemoryTempFileStore.h"

namespace iv::apps {
namespace {

logcat::ForkTicket ticketFor(const std::string& i_capture) {
  logcat::ForkTicket ticket;
  ticket.serial = "R1";
  ticket.capture = i_capture;
  return ticket;
}

// What the logcat runtime was sent, once the window ran the answer.
std::vector<logcat::AppMsg> check(const logcat::ForkTicket& i_ticket,
                                  logcat::MemoryTempFileStore& i_store) {
  logcat::InlineExecutor pool;
  std::vector<WindowTask::Answer> answers;
  std::vector<logcat::AppMsg> sent;
  ForkStart::check(
      i_ticket, i_store, pool,
      [&answers](WindowTask::Answer i_answer) {
        answers.push_back(std::move(i_answer));
      },
      mvu::Dispatch<logcat::AppMsg>(
          [&sent](const logcat::AppMsg& i_msg) { sent.push_back(i_msg); }));
  // Nothing is sent from the pool's thread.
  REQUIRE(sent.empty());
  for (const WindowTask::Answer& answer : answers) {
    answer();
  }
  return sent;
}

}  // namespace

TEST_CASE("ForkStart: a fork starts on the Logcat page, with its device") {
  const auto shell = ForkStart::shell(ticketFor("logcat-1.log"));
  CHECK(shell.page == integrated::PAGE_LOGCAT);
  CHECK(shell.chosen == std::optional<std::string>("R1"));

  const auto plain = ForkStart::shell(std::nullopt);
  CHECK(plain.page == integrated::PAGE_INTEGRATED);
  CHECK_FALSE(plain.chosen.has_value());
}

TEST_CASE("ForkStart: a text that is not a ticket gives none") {
  CHECK_FALSE(ForkStart::read("hello").has_value());
  CHECK(ForkStart::read(ticketFor("logcat-1.log").encode()).has_value());
}

TEST_CASE("ForkStart: a capture still written arrives as streaming") {
  logcat::MemoryTempFileStore store;
  const auto file = store.create();
  REQUIRE(file.has_value());
  const auto sent = check(ticketFor("logcat-1.log"), store);
  REQUIRE(sent.size() == 1U);
  const auto* const arrived = std::get_if<logcat::ForkArrived>(&sent.front());
  REQUIRE(arrived != nullptr);
  CHECK(arrived->streaming);
  CHECK(arrived->ticket.serial == "R1");
}

TEST_CASE("ForkStart: a capture written no more arrives as not streaming") {
  logcat::MemoryTempFileStore store;
  store.put("logcat-1.log", "a line\n");
  const auto sent = check(ticketFor("logcat-1.log"), store);
  REQUIRE(sent.size() == 1U);
  const auto* const arrived = std::get_if<logcat::ForkArrived>(&sent.front());
  REQUIRE(arrived != nullptr);
  CHECK_FALSE(arrived->streaming);
}

TEST_CASE("ForkStart: a capture that is gone fails") {
  logcat::MemoryTempFileStore store;
  const auto sent = check(ticketFor("logcat-9.log"), store);
  REQUIRE(sent.size() == 1U);
  CHECK(std::holds_alternative<logcat::ForkFailed>(sent.front()));
}

}  // namespace iv::apps
