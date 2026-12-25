// The ingest alone, with no loop: the test gives the events of the channels
// and the timers, and runs the tasks of the file worker itself.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "MemoryTempFileStore.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/logcat/capture/IngestUpdate.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ports/Reactor.h"

namespace iv::logcat {
namespace {

constexpr std::chrono::milliseconds REPLY{10000};
constexpr uint32_t CAPTURE = 1U;

// What the tasks post.
class Mailbox final : public io::ReplyTarget<IngestMsg> {
 public:
  void post(IngestMsg i_msg) override { got.push_back(std::move(i_msg)); }
  std::vector<IngestMsg> got;
};

std::vector<std::byte> bytesOf(const std::string_view i_text) {
  std::vector<std::byte> bytes;
  for (const char letter : i_text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

std::string textOf(const std::vector<std::byte>& i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

// A request to the adb server: its length in hex, then the text.
std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

std::string lineOf(const std::string_view i_message) {
  return std::format("11-29 09:21:04.103  1  2 D Tag: {}\n", i_message);
}

// Whole lines, at least i_size bytes of them.
std::string linesOf(const size_t i_size) {
  const std::string line = lineOf(std::string(100U, 'x'));
  std::string lines;
  lines.reserve(i_size + line.size());
  while (lines.size() < i_size) {
    lines += line;
  }
  return lines;
}

// One ingest, and what its steps gave since the last clear.
class Ingest {
 public:
  Ingest()
      : m_mail(std::make_shared<Mailbox>()),
        m_state(IngestUpdate::initial(io::Reply<IngestMsg>(m_mail), m_store,
                                      REPLY)) {}

  Ingest& operator<<(IngestMsg i_msg) {
    auto step = IngestUpdate::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(step.state);
    for (IngestUpdate::Out& out : step.out) {
      std::visit(
          mvu::Overloaded{
              [this](io::Effect& i_effect) {
                if (auto* const submit = std::get_if<io::Submit>(&i_effect)) {
                  m_tasks.push_back(std::move(submit->task));
                } else {
                  effects.push_back(std::move(i_effect));
                }
              },
              [this](IngestNews& i_news) { news.push_back(std::move(i_news)); },
          },
          out);
    }
    return *this;
  }

  Ingest& event(ports::IoEvent i_event) { return *this << std::move(i_event); }

  Ingest& received(const std::string_view i_text) {
    return event(ports::Received{{0U, CAPTURE}, bytesOf(i_text)});
  }

  Ingest& fired(const IngestUpdate::TimerKind i_kind) {
    return *this << io::TimerFired{IngestUpdate::timerOf(CAPTURE, i_kind)};
  }

  // Runs the tasks that wait, in order, and gives the ingest what they
  // posted. The tasks that this makes wait for the next call.
  Ingest& runTasks() {
    const std::vector<std::unique_ptr<ports::Task>> tasks = std::move(m_tasks);
    m_tasks.clear();
    for (const std::unique_ptr<ports::Task>& task : tasks) {
      task->run();
    }
    std::vector<IngestMsg> got = std::move(m_mail->got);
    m_mail->got.clear();
    for (IngestMsg& msg : got) {
      *this << std::move(msg);
    }
    return *this;
  }

  // From the start to an open log.
  Ingest& open() {
    *this << StartIngest{CAPTURE, "abc", std::nullopt};
    runTasks();
    event(ports::Opened{{0U, CAPTURE}});
    received("OKAY");
    received("OKAY");
    return *this;
  }

  void clear() {
    effects.clear();
    news.clear();
  }

  size_t waiting() const { return m_tasks.size(); }

  template <class Kind>
  std::vector<Kind> effectsOf() const {
    std::vector<Kind> found;
    for (const io::Effect& effect : effects) {
      if (const auto* const one = std::get_if<Kind>(&effect)) {
        found.push_back(*one);
      }
    }
    return found;
  }

  template <class Kind>
  std::vector<const Kind*> newsOf() const {
    std::vector<const Kind*> found;
    for (const IngestNews& one : news) {
      if (const auto* const kind = std::get_if<Kind>(&one)) {
        found.push_back(kind);
      }
    }
    return found;
  }

  bool timerStarted(const IngestUpdate::TimerKind i_kind) const {
    for (const io::StartTimer& start : effectsOf<io::StartTimer>()) {
      if (start.timer == IngestUpdate::timerOf(CAPTURE, i_kind)) {
        return true;
      }
    }
    return false;
  }

  bool timerCancelled(const IngestUpdate::TimerKind i_kind) const {
    for (const io::CancelTimer& cancel : effectsOf<io::CancelTimer>()) {
      if (cancel.timer == IngestUpdate::timerOf(CAPTURE, i_kind)) {
        return true;
      }
    }
    return false;
  }

  MemoryTempFileStore& store() { return m_store; }
  const IngestState& state() const { return m_state; }

  std::vector<io::Effect> effects;
  std::vector<IngestNews> news;

 private:
  MemoryTempFileStore m_store;
  std::shared_ptr<Mailbox> m_mail;
  IngestState m_state;
  std::vector<std::unique_ptr<ports::Task>> m_tasks;
};

TEST_CASE("An ingest asks the adb server for the device's log") {
  Ingest ingest;

  ingest << StartIngest{CAPTURE, "abc", std::nullopt};
  REQUIRE(ingest.waiting() == 1U);  // the file is made first
  CHECK(ingest.effects.empty());
  ingest.runTasks();

  REQUIRE(ingest.newsOf<IngestMade>().size() == 1U);
  CHECK(ingest.newsOf<IngestMade>()[0]->path == "logcat-1.log");
  REQUIRE(ingest.effectsOf<io::Open>().size() == 1U);
  CHECK(ingest.effectsOf<io::Open>()[0].channel == CAPTURE);
  CHECK(ingest.timerStarted(IngestUpdate::TIMER_KIND_REPLY));

  ingest.clear();
  ingest.event(ports::Opened{{0U, CAPTURE}});
  REQUIRE(ingest.effectsOf<io::Send>().size() == 1U);
  CHECK(textOf(ingest.effectsOf<io::Send>()[0].bytes) ==
        request("host:transport:abc"));

  ingest.clear();
  ingest.received("OKAY");
  REQUIRE(ingest.effectsOf<io::Send>().size() == 1U);
  CHECK(textOf(ingest.effectsOf<io::Send>()[0].bytes) ==
        request("exec:logcat -v threadtime -T 1"));
  CHECK(ingest.newsOf<IngestStarted>().empty());

  ingest.clear();
  ingest.received("OKAY");
  CHECK(ingest.newsOf<IngestStarted>().size() == 1U);
  CHECK(ingest.timerCancelled(IngestUpdate::TIMER_KIND_REPLY));
}

TEST_CASE("Lines are written at once, then at most every 100 ms") {
  Ingest ingest;
  ingest.open();
  ingest.clear();

  ingest.received(lineOf("one") + "half");
  REQUIRE(ingest.waiting() == 1U);
  CHECK(ingest.timerStarted(IngestUpdate::TIMER_KIND_WRITE));
  ingest.runTasks();
  CHECK(ingest.store().content("logcat-1.log") == lineOf("one"));
  REQUIRE(ingest.newsOf<IngestGrew>().size() == 1U);
  CHECK(ingest.newsOf<IngestGrew>()[0]->extent.size == lineOf("one").size());

  // The next lines wait for the timer.
  ingest.received(" a line\n");
  CHECK(ingest.waiting() == 0U);
  ingest.fired(IngestUpdate::TIMER_KIND_WRITE);
  REQUIRE(ingest.waiting() == 1U);
  ingest.runTasks();
  CHECK(ingest.store().content("logcat-1.log") ==
        lineOf("one") + "half a line\n");

  // With nothing to write, the timer only lets the next lines go at once.
  ingest.fired(IngestUpdate::TIMER_KIND_WRITE);
  CHECK(ingest.waiting() == 0U);
  ingest.received(lineOf("two"));
  CHECK(ingest.waiting() == 1U);
}

TEST_CASE("A megabyte of lines is written without waiting for the timer") {
  Ingest ingest;
  ingest.open();
  ingest.received(lineOf("one"));
  ingest.runTasks();

  ingest.received(linesOf(IngestUpdate::WRITE_SIZE / 2U));
  CHECK(ingest.waiting() == 0U);
  ingest.received(linesOf(IngestUpdate::WRITE_SIZE / 2U));
  CHECK(ingest.waiting() == 1U);
}

TEST_CASE("With 8 MB held, the device is not read until a write ends") {
  Ingest ingest;
  ingest.open();
  ingest.received(lineOf("one"));
  REQUIRE(ingest.waiting() == 1U);  // the write runs, and holds the file
  ingest.clear();

  ingest.received(linesOf(IngestUpdate::HOLD_LIMIT - 1024U));
  CHECK(ingest.effectsOf<io::PauseRead>().empty());
  ingest.received(linesOf(2048U));
  CHECK(ingest.effectsOf<io::PauseRead>().size() == 1U);
  CHECK(ingest.waiting() == 1U);

  // The write ends, and what is held is written next.
  ingest.runTasks();
  CHECK(ingest.effectsOf<io::ResumeRead>().size() == 1U);
  CHECK(ingest.waiting() == 1U);
}

TEST_CASE("An adb server that does not answer ends the stream") {
  Ingest ingest;
  ingest << StartIngest{CAPTURE, "abc", std::nullopt};
  ingest.runTasks();
  ingest.event(ports::Opened{{0U, CAPTURE}});
  ingest.clear();

  ingest.fired(IngestUpdate::TIMER_KIND_REPLY);
  CHECK(ingest.effectsOf<io::Close>().size() == 1U);
  ingest.runTasks();

  REQUIRE(ingest.newsOf<IngestEnded>().size() == 1U);
  const IngestEnded& ended = *ingest.newsOf<IngestEnded>()[0];
  CHECK(ended.extent.ended);
  CHECK(ended.error.value_or(base::Error{}).message ==
        "the adb server did not answer");
  CHECK(ingest.state().streams.empty());
}

TEST_CASE("A log that the adb server refuses ends the stream, and says why") {
  Ingest ingest;
  ingest << StartIngest{CAPTURE, "abc", std::nullopt};
  ingest.runTasks();
  ingest.event(ports::Opened{{0U, CAPTURE}});
  ingest.received("OKAY");
  ingest.clear();

  ingest.received("FAIL000eno such device");
  CHECK(ingest.effectsOf<io::Close>().size() == 1U);
  CHECK(ingest.newsOf<IngestStarted>().empty());
  ingest.runTasks();

  REQUIRE(ingest.newsOf<IngestEnded>().size() == 1U);
  CHECK(
      ingest.newsOf<IngestEnded>()[0]->error.value_or(base::Error{}).message ==
      "no such device");
}

TEST_CASE("A stream stopped while its file is made never opens a log") {
  Ingest ingest;
  ingest << StartIngest{CAPTURE, "abc", std::nullopt};
  ingest << CancelIngest{CAPTURE};
  ingest.runTasks();

  CHECK(ingest.newsOf<IngestMade>().size() == 1U);
  CHECK(ingest.effectsOf<io::Open>().empty());
  ingest.runTasks();
  REQUIRE(ingest.newsOf<IngestEnded>().size() == 1U);
  CHECK_FALSE(ingest.newsOf<IngestEnded>()[0]->error.has_value());
  CHECK(ingest.state().streams.empty());
}

TEST_CASE("A stopped stream writes the last line, and ends after the write") {
  Ingest ingest;
  ingest.open();
  ingest.received(lineOf("one") + "no end");
  ingest.clear();

  ingest << CancelIngest{CAPTURE};
  CHECK(ingest.effectsOf<io::Close>().size() == 1U);
  CHECK(ingest.newsOf<IngestEnded>().empty());  // the write still runs
  ingest.runTasks();
  ingest.runTasks();
  ingest.runTasks();

  CHECK(ingest.store().content("logcat-1.log") == lineOf("one") + "no end");
  REQUIRE(ingest.newsOf<IngestEnded>().size() == 1U);
  CHECK(ingest.newsOf<IngestEnded>()[0]->extent.size ==
        lineOf("one").size() + 6U);
  CHECK(ingest.state().streams.empty());
}

TEST_CASE("The timers and events of a stream that ended do nothing") {
  Ingest ingest;
  ingest.open();
  ingest << CancelIngest{CAPTURE};
  ingest.runTasks();
  REQUIRE(ingest.state().streams.empty());
  ingest.clear();

  ingest.fired(IngestUpdate::TIMER_KIND_WRITE);
  ingest.fired(IngestUpdate::TIMER_KIND_REPLY);
  ingest.received(lineOf("late"));
  CHECK(ingest.effects.empty());
  CHECK(ingest.news.empty());
  CHECK(ingest.waiting() == 0U);
}

}  // namespace
}  // namespace iv::logcat
