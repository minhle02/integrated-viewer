// Streaming as the whole app handles it: the user's actions, what is asked of
// the streamer and the engine, and what they say.

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

std::vector<Cmd> apply(AppState& o_state, const AppMsg& i_msg) {
  return mvu::Compose::child<AppUpdate>(o_state, i_msg);
}

std::vector<Cmd> press(AppState& o_state, const StreamMsg& i_msg) {
  return apply(o_state, ToStream{i_msg});
}

// The request a command posts, or nullptr.
template <class T>
const T* posted(const std::vector<Cmd>& i_cmds) {
  if (i_cmds.size() != 1U) {
    return nullptr;
  }
  const auto* const post = std::get_if<PostRequest>(&i_cmds.front());
  return post == nullptr ? nullptr : std::get_if<T>(&post->request);
}

// The command of that kind, or nullptr.
template <class T>
const T* commanded(const std::vector<Cmd>& i_cmds) {
  for (const Cmd& cmd : i_cmds) {
    if (const T* const found = std::get_if<T>(&cmd)) {
      return found;
    }
  }
  return nullptr;
}

void list(AppState& o_state, std::vector<ports::Device> i_devices,
          std::optional<base::Error> i_error = std::nullopt) {
  press(o_state,
        DevicesListed{DeviceList{std::move(i_devices), std::move(i_error)}});
}

ports::Device ready(const std::string& i_serial) {
  return {i_serial, ports::DEVICE_STATUS_READY};
}

// The file of the stream in these tests.
ports::FileRef captured() {
  return {ports::VOLUME_ID_CAPTURES, "logcat-7.log"};
}

std::vector<Cmd> report(AppState& o_state, const uint64_t i_ticket,
                        const StreamStatus i_status,
                        std::optional<base::Error> i_error = std::nullopt) {
  return press(o_state, StreamReported{StreamChanged{
                            i_ticket, i_status, std::move(i_error), captured(),
                            JOIN_STATE_NONE}});
}

// A stream from device "abc", running. Its capture is the second load: the
// first closed what there was.
AppState running() {
  AppState state;
  list(state, {ready("abc")});
  press(state, StreamStartPressed{});
  report(state, 1U, STREAM_STATUS_STARTING);
  report(state, 1U, STREAM_STATUS_RUNNING);
  return state;
}

bool isRunning(const AppState& i_state) {
  return std::holds_alternative<StreamRunning>(i_state.stream.phase);
}

TEST_CASE("The only ready device is picked, and kept while it is listed") {
  AppState state;

  list(state, {{"a", ports::DEVICE_STATUS_UNAUTHORIZED}, ready("b")});
  CHECK(state.stream.chosen == "b");

  list(state, {ready("a"), ready("b")});
  CHECK(state.stream.chosen == "b");

  // Kept while listed, ready or not, so that it is there when it comes back.
  list(state, {ready("a"), {"b", ports::DEVICE_STATUS_OFFLINE}});
  CHECK(state.stream.chosen == "b");
  CHECK_FALSE(StreamUpdate::canStart(state.stream));

  list(state, {ready("a")});
  CHECK(state.stream.chosen == "a");
}

TEST_CASE("Of several devices the user picks a ready one") {
  AppState state;
  list(state,
       {ready("a"), ready("b"), {"c", ports::DEVICE_STATUS_UNAUTHORIZED}});
  CHECK_FALSE(state.stream.chosen.has_value());
  CHECK(press(state, StreamStartPressed{}).empty());

  press(state, DeviceChosen{"c"});
  CHECK_FALSE(state.stream.chosen.has_value());

  press(state, DeviceChosen{"b"});
  CHECK(state.stream.chosen == "b");
}

TEST_CASE("Starting a stream takes the place of what is open") {
  AppState state;
  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
  apply(state, ToFiles{FilesOpenPressed{}});
  list(state, {ready("abc")});

  const auto cmds = press(state, StreamStartPressed{});

  REQUIRE(cmds.size() == 2U);
  CHECK(posted<CloseSession>({cmds.front()}) != nullptr);
  const auto* const start = std::get_if<StartStream>(&cmds.back());
  REQUIRE(start != nullptr);
  CHECK(start->serial == "abc");
  CHECK(start->ticket == 1U);
  CHECK(state.run == 2U);
  CHECK(state.stream.serial == "abc");
  CHECK(std::holds_alternative<StreamStarting>(state.stream.phase));
  CHECK(state.files.open.empty());
  CHECK(std::holds_alternative<FilesClosed>(state.files.phase));
  CHECK(state.log.rows.scroll.following);
  // Not again while this one is on its way.
  CHECK(press(state, StreamStartPressed{}).empty());
}

TEST_CASE("The capture is loaded once its file is made") {
  AppState state;
  list(state, {ready("abc")});
  press(state, StreamStartPressed{});

  const auto cmds = report(state, 1U, STREAM_STATUS_STARTING);

  const auto* const open = posted<OpenFiles>(cmds);
  REQUIRE(open != nullptr);
  CHECK(open->files == std::vector<ports::FileRef>{captured()});
  CHECK(state.run == 2U);
  CHECK(state.stream.file == captured());
  CHECK(report(state, 1U, STREAM_STATUS_RUNNING).empty());
  CHECK(isRunning(state));
}

TEST_CASE("A stream whose file cannot be made loads nothing") {
  AppState state;
  list(state, {ready("abc")});
  press(state, StreamStartPressed{});

  const auto cmds = press(
      state,
      StreamReported{StreamChanged{1U,
                                   STREAM_STATUS_STOPPED,
                                   base::Error{base::ERROR_CODE_IO, "no space"},
                                   {},
                                   JOIN_STATE_NONE}});

  CHECK(cmds.empty());
  CHECK(std::holds_alternative<StreamStopped>(state.stream.phase));
  CHECK(state.stream.file.path.empty());
}

TEST_CASE("The stream's news says how it is doing") {
  AppState state = running();
  CHECK(isRunning(state));
  CHECK(state.stream.file.path == "logcat-7.log");

  apply(state, EngineEvent{LoadProgress{2U, 0U, 1U, 10U, 10U, 42U}});
  CHECK(state.stream.lineCount == 42U);
  CHECK_FALSE(state.files.progress.has_value());

  apply(state, EngineEvent{EngineError{2U, 0U, {base::ERROR_CODE_IO, "read"}}});
  CHECK(state.stream.readError.has_value());
  CHECK(state.files.problems.empty());

  report(state, 1U, STREAM_STATUS_STOPPED,
         base::Error{base::ERROR_CODE_IO, "unplugged"});
  const auto* const stopped = std::get_if<StreamStopped>(&state.stream.phase);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->error.value_or(base::Error{}).message == "unplugged");
  CHECK(StreamUpdate::isShown(state.stream));
}

TEST_CASE("Stop asks the streamer to, and only while there is a stream") {
  AppState state = running();

  CHECK(commanded<StopStream>(press(state, StreamStopPressed{})) != nullptr);

  report(state, 1U, STREAM_STATUS_STOPPED);
  CHECK(press(state, StreamStopPressed{}).empty());
  AppState idle;
  CHECK(press(idle, StreamStopPressed{}).empty());
}

TEST_CASE("Pause stops following the log, and resume follows it again") {
  AppState state = running();
  REQUIRE(state.log.rows.scroll.following);

  press(state, StreamPausePressed{});
  CHECK_FALSE(state.log.rows.scroll.following);
  CHECK(isRunning(state));

  press(state, StreamResumePressed{});
  CHECK(state.log.rows.scroll.following);
}

TEST_CASE("New filters check the stream in place, and its news goes on") {
  AppState state = running();
  apply(state, EngineEvent{LoadProgress{2U, 0U, 1U, 10U, 10U, 42U}});

  const auto cmds = apply(state, ToFilters{LevelToggled{LOG_LEVEL_ERROR}});

  REQUIRE(cmds.size() == 1U);
  const auto* const post = std::get_if<PostRequest>(&cmds.front());
  REQUIRE(post != nullptr);
  CHECK(std::holds_alternative<SetLayer>(post->request));
  apply(state, RequestReplied{REQUEST_ORIGIN_FILTERS, std::nullopt});
  // The stream is not read again: it is the same load, and goes on counting.
  CHECK(state.run == 2U);
  CHECK(state.stream.lineCount == 42U);
  apply(state, EngineEvent{LoadProgress{2U, 0U, 1U, 20U, 20U, 60U}});
  CHECK(state.stream.lineCount == 60U);

  report(state, 1U, STREAM_STATUS_STOPPED);
  CHECK(std::holds_alternative<StreamStopped>(state.stream.phase));
}

TEST_CASE("Opening files stops the stream, whose later news is dropped") {
  AppState state = running();
  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
  const auto cmds = apply(state, ToFiles{FilesOpenPressed{}});

  CHECK(commanded<StopStream>(cmds) != nullptr);
  CHECK_FALSE(StreamUpdate::isShown(state.stream));
  report(state, 1U, STREAM_STATUS_STOPPED,
         base::Error{base::ERROR_CODE_IO, "old"});
  CHECK_FALSE(StreamUpdate::isShown(state.stream));
  apply(state, EngineEvent{LoadProgress{3U, 0U, 1U, 5U, 10U, 7U}});
  CHECK(state.files.progress.has_value());
}

TEST_CASE("An earlier stream's news does not touch the new one") {
  AppState state = running();
  report(state, 1U, STREAM_STATUS_STOPPED);
  press(state, StreamStartPressed{});
  REQUIRE(state.stream.ticket == 2U);

  CHECK(report(state, 1U, STREAM_STATUS_STARTING).empty());
  report(state, 1U, STREAM_STATUS_STOPPED);

  CHECK(std::holds_alternative<StreamStarting>(state.stream.phase));
}

TEST_CASE("Devices that cannot be reached say why, and can be tried again") {
  AppState state;

  list(state, {}, base::Error{base::ERROR_CODE_IO, "adb was not found"});

  CHECK(state.stream.devicesError.has_value());
  CHECK(commanded<RetryDevices>(press(state, DevicesRetryPressed{})) !=
        nullptr);
  list(state, {ready("abc")});
  CHECK_FALSE(state.stream.devicesError.has_value());
}

}  // namespace
}  // namespace iv::logcat
