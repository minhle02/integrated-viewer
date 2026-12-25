// A view's intents through the client, the frames, the host program and the
// engine, and the state that comes back: all of them but the pipes, which are
// in memory, and the devices, which are the test's.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "FakeDevices.h"
#include "FakePipes.h"
#include "FakePort.h"
#include "TempFolder.h"
#include "iv/host/FrameReader.h"
#include "iv/host/HostProgram.h"
#include "iv/host/LogWire.h"
#include "iv/logcat/client/AppClient.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/StdFileSystem.h"

namespace iv::logcat {
namespace {

using namespace std::chrono_literals;

// A port whose frames go into the program, and whose files are real.
class LinkedPort final : public FakePort {
 public:
  explicit LinkedPort(host::QueuePipeIn& o_program) : m_program(o_program) {}

  void toProgram(const FrameKind i_kind,
                 const std::span<const std::byte> i_message) override {
    m_program.push(
        host::frameBytes(i_kind, {i_message.begin(), i_message.end()}));
  }

  void copyFile(const std::filesystem::path& i_source,
                const std::filesystem::path& i_destination,
                FileCopied i_done) override {
    std::error_code error;
    std::filesystem::copy_file(i_source, i_destination, error);
    if (error) {
      i_done(
          std::unexpected(base::Error{base::ERROR_CODE_IO, error.message()}));
      return;
    }
    i_done(std::filesystem::file_size(i_destination));
  }

 private:
  host::QueuePipeIn& m_program;
};

// The client on the test's thread, and the program on one of its own.
class Viewer {
 public:
  explicit Viewer()
      : captures(folder.path() / "captures", "logcat"),
        m_program(m_in, m_out,
                  {.disk = &m_disk,
                   .streams = {.devices = &devices,
                               .captures = &captures,
                               .loop = &loop}},
                  {}),
        m_thread([this] { m_code = m_program.run(); }),
        port(m_in),
        client(port, {.streams = true}) {
    client.pump();
  }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() { end(); }

  void send(const std::vector<std::byte>& i_intent) { client.intent(i_intent); }

  // Carries the program's frames to the client until i_done holds, or 10 s.
  // False if it did not.
  bool until(const std::function<bool()>& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (true) {
      deliver();
      if (i_done()) {
        return true;
      }
      if (std::chrono::steady_clock::now() > deadline) {
        return false;
      }
      std::this_thread::sleep_for(1ms);
    }
  }

  // The input ends. Gives the exit code.
  int end() {
    if (m_thread.joinable()) {
      m_in.close();
      m_thread.join();
    }
    return m_code;
  }

  // The errors the program logged.
  std::vector<std::string> errors;

  host::TempFolder folder;
  platform::DiskTempFileStore captures;
  FakeDeviceService devices;
  TestDeviceLoop loop{devices};

 private:
  void deliver() {
    const std::vector<std::byte> bytes = m_out.bytes();
    REQUIRE(m_reader.feed(std::span(bytes).subspan(m_seen)).has_value());
    m_seen = bytes.size();
    while (const auto frame = m_reader.next()) {
      if (frame->kind == host::FRAME_KIND_LOG_MESSAGE) {
        const auto record = host::LogWire::decode(frame->payload);
        REQUIRE(record.has_value());
        if (record->severity >= IV_LOG_LEVEL_ERROR) {
          errors.push_back(record->text);
        }
      } else {
        client.received(static_cast<FrameKind>(frame->kind), frame->payload);
      }
    }
    while (port.pumpAsked) {
      port.pumpAsked = false;
      client.pump();
    }
  }

  platform::StdFileSystem m_disk;
  host::QueuePipeIn m_in;
  host::MemoryPipeOut m_out;
  host::HostProgram m_program;
  host::FrameReader m_reader;
  size_t m_seen = 0U;
  int m_code = -1;
  std::thread m_thread;  // after all it uses

 public:
  LinkedPort port;
  AppClient client;
};

std::string textOf(const viewfb::Cell* const i_cell) {
  return std::string(i_cell->text()->begin(), i_cell->text()->end());
}

// The row numbered i_number, if the view has it.
const viewfb::Row* rowAt(const viewfb::RowsView* const i_rows,
                         const uint64_t i_number) {
  if (i_number < i_rows->first_held() ||
      i_number - i_rows->first_held() >= i_rows->rows()->size()) {
    return nullptr;
  }
  return i_rows->rows()->Get(
      static_cast<flatbuffers::uoffset_t>(i_number - i_rows->first_held()));
}

bool shows(const viewfb::RowsView* const i_rows, const uint64_t i_number,
           const std::string& i_message) {
  const viewfb::Row* const row = rowAt(i_rows, i_number);
  return row != nullptr && textOf(row->message()) == i_message;
}

constexpr viewfb::PanelId LOG = viewfb::PanelId::Log;
constexpr viewfb::PanelId SEARCH = viewfb::PanelId::Search;

TEST_CASE("Client and program: a file is opened, filtered, searched, copied",
          "[client][program]") {
  Viewer viewer;
  const std::filesystem::path file =
      viewer.folder.write("a.log", host::logLines("a", 200));

  viewer.send(Intents::resized(LOG, 10.0));
  viewer.send(Intents::openPaths({file.generic_string()}));
  REQUIRE(viewer.until([&] {
    return viewer.port.files()->phase() == viewfb::FilesPhaseKind::Loaded &&
           viewer.port.log()->rows()->row_count() == 200U &&
           shows(viewer.port.log()->rows(), 0U, "a 0");
  }));

  // "a 1", "a 10" to "a 19" and "a 100" to "a 199".
  viewer.send(Intents::quickMessage("a 1"));
  viewer.send(Intents::bare<viewfb::QuickApply>());
  REQUIRE(viewer.until([&] {
    return viewer.port.log()->rows()->row_count() == 111U &&
           shows(viewer.port.log()->rows(), 0U, "a 1");
  }));
  REQUIRE(rowAt(viewer.port.log()->rows(), 0U)->message()->spans()->size() ==
          1U);

  // Among those: "a 15" and "a 150" to "a 159".
  viewer.send(Intents::resized(SEARCH, 5.0));
  viewer.send(Intents::searchEdit("a 15"));
  viewer.send(Intents::bare<viewfb::Search>());
  REQUIRE(viewer.until([&] {
    return viewer.port.search()->phase() == viewfb::SearchPhaseKind::Done &&
           viewer.port.search()->rows()->row_count() == 11U &&
           shows(viewer.port.search()->rows(), 1U, "a 150");
  }));
  viewer.send(Intents::pressed(SEARCH, 1U));
  REQUIRE(viewer.until([&] {
    return viewer.port.log()->detail() != nullptr &&
           viewer.port.log()->detail()->line() == 151U;
  }));

  // To the top, then down by so many rows. The state says so at once.
  viewer.send(Intents::of([](auto& o_builder) {
    return viewfb::CreateTableToEnd(o_builder, LOG, false);
  }));
  viewer.send(Intents::scrolled(LOG, 50.0));
  REQUIRE(viewer.port.log()->rows()->top_row() == 50U);
  REQUIRE(viewer.until(
      [&] { return shows(viewer.port.log()->rows(), 52U, "a 141"); }));

  viewer.send(Intents::pressed(LOG, 50U));
  viewer.send(Intents::pressed(LOG, 52U, true));
  viewer.send(Intents::copy(LOG));
  REQUIRE(viewer.until([&] {
    return viewer.port.notices()->copy() == viewfb::CopyNotice::Done;
  }));
  REQUIRE(viewer.port.notices()->copied_lines() == 3U);
  REQUIRE(viewer.port.clipboard.find("a 139") != std::string::npos);
  REQUIRE(viewer.port.clipboard.find("a 141") != std::string::npos);

  REQUIRE(viewer.errors.empty());
  REQUIRE(viewer.end() == 0);
}

TEST_CASE("Client and program: a device is streamed, and its capture saved",
          "[client][program]") {
  Viewer viewer;
  const auto log = viewer.devices.addLog();
  viewer.send(Intents::resized(LOG, 10.0));
  REQUIRE(viewer.until([&] { return viewer.devices.isWatched(); }));
  viewer.devices.tell({{ports::Device{"abc", ports::DEVICE_STATUS_READY}}, {}});
  REQUIRE(viewer.until([&] { return viewer.port.stream()->can_start(); }));

  viewer.send(Intents::bare<viewfb::StreamStart>());
  REQUIRE(viewer.until([&] { return viewer.port.stream()->can_save(); }));
  log->send(host::logLines("live", 40));
  REQUIRE(viewer.until([&] {
    return viewer.port.log()->rows()->row_count() == 40U &&
           shows(viewer.port.log()->rows(), 39U, "live 39");
  }));

  viewer.send(Intents::bare<viewfb::StreamSave>());
  REQUIRE(
      viewer.until([&] { return static_cast<bool>(viewer.port.nameWanted); }));
  const std::filesystem::path saved = viewer.folder.path() / "saved.log";
  viewer.port.nameWanted(saved);
  REQUIRE(viewer.until([&] {
    return viewer.port.notices()->save() == viewfb::SaveNotice::Saved;
  }));
  REQUIRE(viewer.port.notices()->saved_bytes() ==
          host::logLines("live", 40).size());
  REQUIRE(std::filesystem::exists(saved));

  viewer.send(Intents::bare<viewfb::StreamStop>());
  REQUIRE(viewer.until([&] { return !viewer.port.stream()->active(); }));
  REQUIRE(viewer.errors.empty());
  REQUIRE(viewer.end() == 0);
}

}  // namespace
}  // namespace iv::logcat
