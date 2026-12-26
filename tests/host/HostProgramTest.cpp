#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <variant>
#include <vector>

#include "FakeDevices.h"
#include "FakePipes.h"
#include "TempFolder.h"
#include "iv/host/FrameReader.h"
#include "iv/host/HostProgram.h"
#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/wire/StreamWire.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/platform/DiskTempFileStore.h"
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
  void send(const logcat::StreamRequest& i_request) {
    sendFrame(FRAME_KIND_STREAM_MESSAGE, logcat::StreamWire::encode(i_request));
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
  bool waitForStream(
      const std::function<bool(const logcat::StreamEvent&)>& i_is) {
    return waitFor([&] {
      for (const logcat::StreamEvent& event : m_streamEvents) {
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

  const std::vector<logcat::StreamEvent>& streamEvents() const {
    return m_streamEvents;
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
      } else if (frame->kind == FRAME_KIND_STREAM_MESSAGE) {
        const auto message = logcat::StreamWire::decode(frame->payload);
        REQUIRE(message.has_value());
        const auto* const event = std::get_if<logcat::StreamEvent>(&*message);
        REQUIRE(event != nullptr);
        m_streamEvents.push_back(*event);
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
  std::vector<logcat::StreamEvent> m_streamEvents;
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

HostPorts portsWithDisk(ports::FileSystem& i_disk) {
  HostPorts ports;
  ports.disk = &i_disk;
  return ports;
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
    Conversation talk(portsWithDisk(disk));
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

// The streams: a fake device service, and a folder of the test's own for the
// logs that are written.
namespace {

struct StreamRig {
  StreamRig() : captures(folder.path() / "captures", "logcat") {}

  HostPorts ports() {
    return {
        .streams = {.devices = &devices, .captures = &captures, .loop = &loop}};
  }

  TempFolder folder;
  platform::DiskTempFileStore captures;
  logcat::FakeDeviceService devices;
  logcat::TestDeviceLoop loop{devices};
};

bool isStream(const logcat::StreamEvent& i_event, const uint64_t i_ticket,
              const logcat::StreamStatus i_status) {
  const auto* const changed = std::get_if<logcat::StreamChanged>(&i_event);
  return changed != nullptr && changed->ticket == i_ticket &&
         changed->status == i_status;
}

logcat::StreamChanged streamOf(const Conversation& i_talk,
                               const logcat::StreamStatus i_status) {
  for (const logcat::StreamEvent& event : i_talk.streamEvents()) {
    if (const auto* const changed = std::get_if<logcat::StreamChanged>(&event);
        changed != nullptr && changed->status == i_status) {
      return *changed;
    }
  }
  return {};
}

}  // namespace

TEST_CASE("HostProgram: the devices are told of, and a retry is passed on",
          "[host][program][stream]") {
  StreamRig rig;
  Conversation talk(rig.ports());
  REQUIRE(talk.waitFor([&] { return rig.devices.isWatched(); }));

  rig.devices.tell({{ports::Device{"abc", ports::DEVICE_STATUS_READY}}, {}});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    const auto* const list = std::get_if<logcat::DeviceList>(&i_event);
    return list != nullptr && list->devices.size() == 1U &&
           list->devices[0].serial == "abc";
  }));

  talk.send(logcat::RetryDevices{});
  CHECK(talk.waitFor([&] { return rig.devices.retryCount() == 1U; }));
  CHECK(talk.end() == 0);
}

TEST_CASE(
    "HostProgram: a stream is written to a file the engine reads as it grows",
    "[host][program][stream]") {
  StreamRig rig;
  const auto log = rig.devices.addLog();
  Conversation talk(rig.ports());

  talk.send(logcat::StartStream{"abc", 7U, {}});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 7U, logcat::STREAM_STATUS_STARTING);
  }));
  const logcat::StreamChanged starting =
      streamOf(talk, logcat::STREAM_STATUS_STARTING);
  CHECK(starting.file.volume == ports::VOLUME_ID_CAPTURES);
  // The wire carries a path with '/' on every system.
  CHECK(starting.file.path.generic_string().starts_with(
      (rig.folder.path() / "captures").generic_string()));

  // The file is opened, as the app does once it is told of it.
  talk.send(logcat::OpenFiles{{starting.file}});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 7U, logcat::STREAM_STATUS_RUNNING);
  }));
  log->send(logLines("live", 40));
  log->end();
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 7U, logcat::STREAM_STATUS_STOPPED);
  }));
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::LoadFinished>(i_event);
  }));

  talk.send(logcat::FetchRows{uint64_t{0}, 100U});
  REQUIRE(talk.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::RowsReady>(i_event);
  }));
  for (const Event& event : talk.events()) {
    if (const auto* const ready = std::get_if<logcat::RowsReady>(&event)) {
      CHECK(ready->rowCount == 40U);
    }
    CHECK_FALSE(std::holds_alternative<logcat::EngineError>(event));
  }
  CHECK(talk.end() == 0);
}

TEST_CASE(
    "HostProgram: a stream that is stopped ends, and keeps what it brought",
    "[host][program][stream]") {
  StreamRig rig;
  const auto log = rig.devices.addLog();
  Conversation talk(rig.ports());
  talk.send(logcat::StartStream{"abc", 1U, {}});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 1U, logcat::STREAM_STATUS_RUNNING);
  }));
  log->send(logLines("kept", 10));
  talk.send(logcat::StopStream{});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 1U, logcat::STREAM_STATUS_STOPPED);
  }));
  const logcat::StreamChanged stopped =
      streamOf(talk, logcat::STREAM_STATUS_STOPPED);
  CHECK_FALSE(stopped.error.has_value());
  CHECK(talk.end() == 0);
}

TEST_CASE("HostProgram: streams that were not asked for are refused in words",
          "[host][program][stream]") {
  Conversation talk;  // no streams
  talk.send(logcat::RetryDevices{});
  talk.send(logcat::StartStream{"abc", 9U, {}});
  talk.send(logcat::StopStream{});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 9U, logcat::STREAM_STATUS_STOPPED);
  }));
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return std::holds_alternative<logcat::DeviceList>(i_event);
  }));
  const logcat::StreamChanged stopped =
      streamOf(talk, logcat::STREAM_STATUS_STOPPED);
  REQUIRE(stopped.error.has_value());
  CHECK(stopped.error.value_or(base::Error{})
            .message.contains("streams nothing"));
  CHECK(talk.streamEvents().size() == 2U);  // and nothing for the stop
  CHECK(talk.end() == 0);
}

TEST_CASE(
    "HostProgram: a file of the captures is the host's to give, not a viewer's",
    "[host][program][stream]") {
  const TempFolder folder;
  const auto path = folder.write("logcat-1.log", logLines("x", 5));
  Conversation talk;  // no streams
  talk.send(logcat::OpenFiles{{{ports::VOLUME_ID_CAPTURES, path}}});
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

TEST_CASE(
    "HostProgram: what is wrong in a message about streams ends the program",
    "[host][program][stream]") {
  SECTION("bytes that are not a message") {
    Conversation talk;
    talk.sendFrame(FRAME_KIND_STREAM_MESSAGE, std::vector<std::byte>(30U));
    CHECK(talk.codeAfterItEnds() == 1);
    CHECK(talk.logsWith("wrong message about streams") == 1U);
  }
  SECTION("news, which only the program may send") {
    Conversation talk;
    talk.sendFrame(FRAME_KIND_STREAM_MESSAGE,
                   logcat::StreamWire::encode(logcat::DeviceList{}));
    CHECK(talk.codeAfterItEnds() == 1);
    CHECK(talk.logsWith("wrong message about streams") == 1U);
  }
}

TEST_CASE("HostProgram: the input ending while a stream runs stops it",
          "[host][program][stream]") {
  StreamRig rig;
  const auto log = rig.devices.addLog();
  Conversation talk(rig.ports());
  talk.send(logcat::StartStream{"abc", 1U, {}});
  REQUIRE(talk.waitForStream([](const logcat::StreamEvent& i_event) {
    return isStream(i_event, 1U, logcat::STREAM_STATUS_RUNNING);
  }));
  CHECK(talk.end() == 0);
  CHECK(log->isCancelled());
  CHECK_FALSE(rig.devices.isWatched());
}

}  // namespace iv::host
