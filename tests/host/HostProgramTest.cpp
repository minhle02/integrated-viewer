#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <variant>
#include <vector>

#include "FakePipes.h"
#include "TempFolder.h"
#include "iv/host/FrameReader.h"
#include "iv/host/HostProgram.h"
#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/FileRefs.h"

namespace iv::host {
namespace {

using namespace std::chrono_literals;
using logcat::Event;

// A HostProgram run as a host runs it: a thread of its own, frames put in
// while it runs, and what comes out read as frames.
class Conversation {
 public:
  explicit Conversation(const HostPorts i_ports = {},
                        const HostSettings& i_settings = {})
      : m_program(m_in, m_out, i_ports, i_settings),
        m_thread([this] { m_code = m_program.run(); }) {}
  Conversation(const Conversation&) = delete;
  Conversation& operator=(const Conversation&) = delete;
  ~Conversation() {
    m_in.close();
    if (m_thread.joinable()) {
      m_thread.join();
    }
  }

  void sendFrame(const uint8_t i_kind,
                 const std::vector<std::byte>& i_payload) {
    m_in.push(frameBytes(i_kind, i_payload));
  }
  void send(const logcat::Request& i_request) {
    sendFrame(FRAME_KIND_ENGINE_MESSAGE, logcat::Wire::encode(i_request));
  }
  void send(const VirtualFileMessage& i_message) {
    sendFrame(FRAME_KIND_VIRTUAL_FILE_MESSAGE,
              VirtualFileWire::encode(i_message));
  }
  // A host's file: added with its disk path, and complete.
  void serve(const std::string& i_name, const std::filesystem::path& i_disk) {
    send(FileAdded{i_name, i_disk.string(), "id:" + i_name});
    send(FileCompleted{i_name});
  }

  // Reads what came out until i_done holds, or 10 s. False if it did not.
  bool waitFor(const std::function<bool()>& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (true) {
      collect();
      if (i_done()) {
        return true;
      }
      if (std::chrono::steady_clock::now() > deadline) {
        return false;
      }
      std::this_thread::sleep_for(1ms);
    }
  }
  bool waitForEvent(const std::function<bool(const Event&)>& i_is) {
    return waitFor([&] {
      for (const Event& event : m_events) {
        if (i_is(event)) {
          return true;
        }
      }
      return false;
    });
  }
  bool waitForRefusal() {
    return waitFor([&] { return !m_refusals.empty(); });
  }

  // The input ends. Gives the exit code.
  int end() {
    m_in.close();
    m_thread.join();
    collect();
    return m_code;
  }
  // The code of a program that ends by itself.
  int codeAfterItEnds() {
    m_thread.join();
    collect();
    return m_code;
  }

  template <typename T>
  size_t count() const {
    size_t number = 0U;
    for (const Event& event : m_events) {
      number += std::holds_alternative<T>(event) ? 1U : 0U;
    }
    return number;
  }

  // The log records with this text in them.
  size_t logsWith(const std::string& i_text) const {
    size_t number = 0U;
    for (const LogRecord& log : m_logs) {
      number += log.text.contains(i_text) ? 1U : 0U;
    }
    return number;
  }

  const std::vector<Event>& events() const { return m_events; }
  const std::vector<VirtualFileMessage>& files() const { return m_files; }
  const std::vector<LogRecord>& logs() const { return m_logs; }
  const std::vector<Frame>& frames() const { return m_frames; }
  MemoryPipeOut& out() { return m_out; }

 private:
  // Takes in the frames that have come out since the last time.
  void collect() {
    const std::vector<std::byte> bytes = m_out.bytes();
    REQUIRE(m_reader.feed(std::span(bytes).subspan(m_seen)).has_value());
    m_seen = bytes.size();
    while (auto frame = m_reader.next()) {
      m_frames.push_back(*frame);
      if (frame->kind == FRAME_KIND_ENGINE_MESSAGE) {
        if (auto events = logcat::Wire::decodeEvents(frame->payload)) {
          m_events.insert(m_events.end(), events->begin(), events->end());
        } else {
          REQUIRE(logcat::Wire::decodeRequestError(frame->payload).has_value());
          m_refusals.push_back(frame->payload);
        }
      } else if (frame->kind == FRAME_KIND_VIRTUAL_FILE_MESSAGE) {
        m_files.push_back(
            VirtualFileWire::decode(frame->payload).value_or(FileRemoved{}));
      } else if (frame->kind == FRAME_KIND_LOG_MESSAGE) {
        m_logs.push_back(LogWire::decode(frame->payload).value_or(LogRecord{}));
      }
    }
  }

  QueuePipeIn m_in;
  MemoryPipeOut m_out;
  HostProgram m_program;
  FrameReader m_reader;
  size_t m_seen = 0U;
  std::vector<Frame> m_frames;
  std::vector<Event> m_events;
  std::vector<std::vector<std::byte>> m_refusals;
  std::vector<VirtualFileMessage> m_files;
  std::vector<LogRecord> m_logs;
  int m_code = -1;
  std::thread m_thread;  // last: it starts using the rest
};

HostSettings levelOf(const uint8_t i_level) {
  HostSettings settings;
  settings.logLevel = i_level;
  return settings;
}

HostSettings limitOf(const uint32_t i_maxFrameBytes) {
  HostSettings settings;
  settings.maxFrameBytes = i_maxFrameBytes;
  return settings;
}

logcat::OpenFiles openHost(const std::vector<std::string>& i_names) {
  return logcat::OpenFiles{ports::FileRefs::of(
      ports::VOLUME_ID_HOST, {i_names.begin(), i_names.end()})};
}

}  // namespace

TEST_CASE("HostProgram: a file the host serves is loaded, and its rows come",
          "[host][program]") {
  const TempFolder folder;
  Conversation talk;
  talk.serve("T1/a.log", folder.write("a.log", logLines("a", 120)));
  talk.send(openHost({"T1/a.log"}));
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::LoadFinished>(i_event);
  }));

  talk.send(logcat::FetchRows{uint64_t{0}, 50U});
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::RowsReady>(i_event);
  }));
  for (const Event& event : talk.events()) {
    if (const auto* const ready = std::get_if<logcat::RowsReady>(&event)) {
      CHECK(ready->rowCount == 120U);
      CHECK(ready->rows.size() == 50U);
    }
  }
  CHECK(talk.end() == 0);
}

TEST_CASE("HostProgram: a file not complete is asked for, and waited for",
          "[host][program]") {
  const TempFolder folder;
  const auto path = folder.path() / "b.log";
  Conversation talk;
  talk.send(FileAdded{"T1/b.log", path.string(), "id:b"});
  talk.send(openHost({"T1/b.log"}));

  REQUIRE(talk.waitFor([&] { return !talk.files().empty(); }));
  const auto* const wanted = std::get_if<FileWanted>(&talk.files().front());
  REQUIRE(wanted != nullptr);
  CHECK(wanted->name == "T1/b.log");
  CHECK(talk.count<logcat::LoadFinished>() == 0U);

  folder.write("b.log", logLines("b", 60));
  talk.send(FileCompleted{"T1/b.log"});
  CHECK(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::LoadFinished>(i_event);
  }));
  CHECK(talk.end() == 0);
}

TEST_CASE("HostProgram: a file that failed says why, and no path",
          "[host][program]") {
  Conversation talk;
  talk.send(FileAdded{"T1/c.log", "/secret/place/c.log", "id:c"});
  talk.send(FileFailed{"T1/c.log", "the zip is bad"});
  talk.send(openHost({"T1/c.log"}));
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::EngineError>(i_event);
  }));
  for (const Event& event : talk.events()) {
    if (const auto* const error = std::get_if<logcat::EngineError>(&event)) {
      CHECK(error->error.message.contains("the zip is bad"));
      CHECK_FALSE(error->error.message.contains("secret"));
    }
  }
  CHECK(talk.end() == 0);
}

TEST_CASE("HostProgram: files of the machine need the port for them",
          "[host][program]") {
  const TempFolder folder;
  const auto path = folder.write("own.log", logLines("own", 80));
  const logcat::OpenFiles open{
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {path})};

  SECTION("without it, the load fails") {
    Conversation talk;
    talk.send(open);
    REQUIRE(talk.waitForEvent([](const Event& i_event) {
      return std::holds_alternative<logcat::EngineError>(i_event);
    }));
    for (const Event& event : talk.events()) {
      if (const auto* const error = std::get_if<logcat::EngineError>(&event)) {
        CHECK(error->error.message.contains("not a file of the host"));
      }
    }
    CHECK(talk.end() == 0);
  }
  SECTION("with it, the file is read") {
    platform::StdFileSystem disk;
    Conversation talk({.caches = nullptr, .disk = &disk});
    talk.send(open);
    CHECK(talk.waitForEvent([](const Event& i_event) {
      return std::holds_alternative<logcat::LoadFinished>(i_event);
    }));
    CHECK(talk.end() == 0);
  }
}

TEST_CASE(
    "HostProgram: bytes that are not a request are refused, and it goes on",
    "[host][program]") {
  const TempFolder folder;
  Conversation talk;
  talk.sendFrame(FRAME_KIND_ENGINE_MESSAGE, {std::byte{1}, std::byte{2}});
  REQUIRE(talk.waitForRefusal());

  talk.serve("T1/a.log", folder.write("a.log", logLines("a", 30)));
  talk.send(openHost({"T1/a.log"}));
  CHECK(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::LoadFinished>(i_event);
  }));
  CHECK(talk.end() == 0);
}

TEST_CASE("HostProgram: a wrong message about files ends it, with a fatal log",
          "[host][program]") {
  Conversation talk;
  talk.sendFrame(FRAME_KIND_VIRTUAL_FILE_MESSAGE, {std::byte{9}, std::byte{9}});
  CHECK(talk.codeAfterItEnds() == 1);
  REQUIRE(talk.logs().size() >= 1U);
  CHECK(talk.logs().back().severity == IV_LOG_LEVEL_FATAL);
  CHECK(talk.logsWith("wrong message about files") == 1U);
}

TEST_CASE(
    "HostProgram: a frame it does not know, or a log from the host, is "
    "skipped",
    "[host][program]") {
  const auto frames = [](Conversation& o_talk) {
    o_talk.sendFrame(9U, {std::byte{1}});
    o_talk.sendFrame(FRAME_KIND_LOG_MESSAGE,
                     LogWire::encode(LogRecord{3U, 1U, "from the host", 0U}));
    // Taken in order, so that when this is refused those are done.
    o_talk.sendFrame(FRAME_KIND_ENGINE_MESSAGE, {std::byte{1}});
  };

  SECTION("a warning says so") {
    Conversation talk;
    frames(talk);
    REQUIRE(talk.waitForRefusal());
    CHECK(talk.logsWith("kind 9 is not known") == 1U);
    CHECK(talk.logsWith("log frame came from the host") == 1U);
    CHECK(talk.end() == 0);
  }
  SECTION("at the level of errors it is not said") {
    Conversation talk({}, levelOf(IV_LOG_LEVEL_ERROR));
    frames(talk);
    REQUIRE(talk.waitForRefusal());
    CHECK(talk.logs().empty());
    CHECK(talk.end() == 0);
  }
}

TEST_CASE("HostProgram: the end of the input ends it in order",
          "[host][program]") {
  const TempFolder folder;
  Conversation talk;
  talk.serve("T1/a.log", folder.write("a.log", logLines("a", 500)));
  talk.send(openHost({"T1/a.log"}));
  CHECK(talk.end() == 0);  // at once, with the load perhaps not done
  // What was written is whole frames, to the end.
  FrameReader reader;
  REQUIRE(reader.feed(talk.out().bytes()).has_value());
  CHECK_FALSE(reader.midFrame());
}

TEST_CASE(
    "HostProgram: a pipe out that breaks ends it, while the input is open",
    "[host][program]") {
  const TempFolder folder;
  Conversation talk;
  talk.out().failAfter(0U);
  talk.serve("T1/a.log", folder.write("a.log", logLines("a", 40)));
  talk.send(openHost({"T1/a.log"}));
  // The first event it writes fails. Nobody closes the input.
  CHECK(talk.codeAfterItEnds() == 1);
}

TEST_CASE("HostProgram: a frame in that is above the limit ends it",
          "[host][program]") {
  Conversation talk({}, limitOf(100U));
  talk.sendFrame(FRAME_KIND_ENGINE_MESSAGE, std::vector<std::byte>(101U));
  CHECK(talk.codeAfterItEnds() == 1);
}

TEST_CASE("HostProgram: no frame out is above the limit", "[host][program]") {
  const TempFolder folder;
  constexpr uint32_t LIMIT = 3000U;
  Conversation talk({}, limitOf(LIMIT));
  talk.serve("T1/a.log", folder.write("a.log", logLines("a", 400)));
  talk.send(openHost({"T1/a.log"}));
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::LoadFinished>(i_event);
  }));
  talk.send(logcat::FetchRows{uint64_t{0}, 400U});  // far more than LIMIT
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::RowsReady>(i_event);
  }));
  for (const Frame& frame : talk.frames()) {
    CHECK(frame.payload.size() <= LIMIT);
  }
  for (const Event& event : talk.events()) {
    if (const auto* const ready = std::get_if<logcat::RowsReady>(&event)) {
      CHECK(ready->rows.empty());  // sent without its rows
      CHECK(ready->rowCount == 400U);
    }
  }
  CHECK(talk.logsWith("sent without its rows") == 1U);
  CHECK(talk.end() == 0);
}

}  // namespace iv::host
