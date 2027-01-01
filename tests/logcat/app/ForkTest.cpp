// A log opened in a new window: the ticket that the window is given, and what
// the app does with it at both ends.

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/ForkTicket.h"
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

template <class T>
const T* commanded(const std::vector<Cmd>& i_cmds) {
  for (const Cmd& cmd : i_cmds) {
    if (const T* const found = std::get_if<T>(&cmd)) {
      return found;
    }
  }
  return nullptr;
}

// The files that a command opens, or none.
std::vector<ports::FileRef> opened(const std::vector<Cmd>& i_cmds) {
  for (const Cmd& cmd : i_cmds) {
    if (const auto* const post = std::get_if<PostRequest>(&cmd)) {
      if (const auto* const open = std::get_if<OpenFiles>(&post->request)) {
        return open->files;
      }
    }
  }
  return {};
}

void list(AppState& o_state, std::vector<ports::Device> i_devices,
          std::optional<base::Error> i_error = std::nullopt) {
  press(o_state,
        DevicesListed{DeviceList{std::move(i_devices), std::move(i_error)}});
}

ports::Device ready(const std::string& i_serial) {
  return {i_serial, ports::DEVICE_STATUS_READY};
}

ports::FileRef source() {
  return {ports::VOLUME_ID_CAPTURES, "/run/temp-live-run/logcat-1.log"};
}

ForkTicket ticket() {
  ForkTicket made;
  made.serial = "R8YL70ED51F";
  made.capture = source().path;
  made.quick.tag = TextMatch{"libc", true};
  made.quick.message = TextMatch{"a&b=c %d", false};
  made.quick.levels = 0b0110000;
  made.time = {TimePoints::read({"11-20", "14:05:00.000"}),
               TimePoints::read({"2026-11-21", "00:10:59.999"})};
  return made;
}

bool same(const std::optional<TextMatch>& i_a,
          const std::optional<TextMatch>& i_b) {
  return i_a.has_value() == i_b.has_value() &&
         (!i_a ||
          (i_a->pattern == i_b->pattern && i_a->ignoreCase == i_b->ignoreCase));
}

TEST_CASE("A fork ticket goes round as text") {
  const ForkTicket sent = ticket();
  const std::string text = sent.encode();
  // One word of a command line, and safe in an address.
  CHECK(text.find_first_of(" #?\"'") == std::string::npos);

  const auto got = ForkTicket::decode(text);
  REQUIRE(got.has_value());
  const ForkTicket back = got.value_or(ForkTicket{});
  CHECK(back.serial == sent.serial);
  CHECK(back.capture == sent.capture);
  CHECK(back.quick.levels == sent.quick.levels);
  CHECK(same(back.quick.tag, sent.quick.tag));
  CHECK(same(back.quick.message, sent.quick.message));
  CHECK_FALSE(back.quick.pid.has_value());
  CHECK_FALSE(back.quick.tid.has_value());
  CHECK(back.time == sent.time);
}

TEST_CASE("A fork ticket keeps text of any language, and an empty field") {
  ForkTicket sent = ticket();
  sent.capture = "/로그/logcat-1.log";
  sent.quick.pid = TextMatch{"", false};
  const auto got = ForkTicket::decode(sent.encode());
  REQUIRE(got.has_value());
  const ForkTicket back = got.value_or(ForkTicket{});
  CHECK(back.capture == sent.capture);
  CHECK(same(back.quick.pid, sent.quick.pid));
}

TEST_CASE("A text that is not a ticket of this version gives none") {
  CHECK_FALSE(ForkTicket::decode("").has_value());
  CHECK_FALSE(ForkTicket::decode("v=2&serial=a&capture=b").has_value());
  CHECK_FALSE(ForkTicket::decode("v=1&capture=b").has_value());
  CHECK_FALSE(ForkTicket::decode("v=1&serial=a").has_value());
  CHECK_FALSE(ForkTicket::decode("v=1&serial=a&capture=%4").has_value());
  CHECK_FALSE(
      ForkTicket::decode("v=1&serial=a&capture=b&levels=x").has_value());
  CHECK_FALSE(ForkTicket::decode("v=1&serial").has_value());
  CHECK_FALSE(
      ForkTicket::decode("v=1&serial=a&capture=b&from=14:05").has_value());
  // As a window without a time filter gives it.
  const auto plain = ForkTicket::decode("v=1&serial=a&capture=b");
  CHECK(plain.value_or(ticket()).time == TimeLimits{});
  CHECK(ForkTicket::decode("v=1&serial=a&capture=b").has_value());
}

// A stream from device "abc", with its capture told.
AppState streaming() {
  AppState state;
  list(state, {ready("abc")});
  press(state, StreamStartPressed{});
  press(state, StreamReported{
                   StreamChanged{1U,
                                 STREAM_STATUS_STARTING,
                                 std::nullopt,
                                 {ports::VOLUME_ID_CAPTURES, "/c/logcat-9.log"},
                                 JOIN_STATE_NONE}});
  return state;
}

TEST_CASE("New window gives the ticket of the stream shown") {
  AppState state = streaming();
  apply(state, ToFilters{QuickEdited{std::nullopt, std::nullopt,
                                     TextMatch{"libc", false}, std::nullopt}});

  const auto cmds = apply(state, NewWindowPressed{});
  const auto* const open = commanded<OpenWindow>(cmds);
  REQUIRE(open != nullptr);
  const auto got = ForkTicket::decode(open->ticket);
  REQUIRE(got.has_value());
  const ForkTicket back = got.value_or(ForkTicket{});
  CHECK(back.serial == "abc");
  CHECK(back.capture == std::filesystem::path("/c/logcat-9.log"));
  CHECK(same(back.quick.tag, TextMatch{"libc", false}));

  // Also once it has stopped.
  press(state, StreamReported{
                   StreamChanged{1U,
                                 STREAM_STATUS_STOPPED,
                                 std::nullopt,
                                 {ports::VOLUME_ID_CAPTURES, "/c/logcat-9.log"},
                                 JOIN_STATE_NONE}});
  CHECK(AppUpdate::canFork(state));
}

TEST_CASE("New window does nothing for files, or for no log") {
  AppState state;
  CHECK_FALSE(AppUpdate::canFork(state));
  CHECK(commanded<OpenWindow>(apply(state, NewWindowPressed{})) == nullptr);

  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
  apply(state, ToFiles{FilesOpenPressed{}});
  CHECK_FALSE(AppUpdate::canFork(state));
  CHECK(commanded<OpenWindow>(apply(state, NewWindowPressed{})) == nullptr);
}

TEST_CASE("A window that cannot open says so") {
  AppState state = streaming();
  apply(state, NewWindowFailed{base::Error{base::ERROR_CODE_UNKNOWN, "no"}});
  CHECK(state.forkNote == "no");
}

TEST_CASE("A fork of a stream that stopped opens its capture as a file") {
  AppState state;
  const auto cmds = apply(state, ForkArrived{ticket(), false});

  REQUIRE(opened(cmds).size() == 1U);
  CHECK(opened(cmds).front() == source());
  CHECK(commanded<StartStream>(cmds) == nullptr);
  REQUIRE(state.forkNote.has_value());
  CHECK(state.forkNote.value_or("").find("had stopped") != std::string::npos);
  // The quick filter came along.
  CHECK(same(state.filters.quick.tag, ticket().quick.tag));
  CHECK(state.filters.quick.levels == ticket().quick.levels);
}

TEST_CASE("A fork of a running stream joins it once the device is ready") {
  AppState state;
  // Before the devices are known: it waits.
  auto cmds = apply(state, ForkArrived{ticket(), true});
  CHECK(commanded<StartStream>(cmds) == nullptr);
  CHECK(state.stream.chosen == "R8YL70ED51F");

  cmds = press(state, DevicesListed{DeviceList{{ready("R8YL70ED51F")}, {}}});
  const auto* const start = commanded<StartStream>(cmds);
  REQUIRE(start != nullptr);
  CHECK(start->serial == "R8YL70ED51F");
  CHECK(start->join == std::optional(source()));
  CHECK(state.stream.joinState == JOIN_STATE_JOINING);
  CHECK_FALSE(state.stream.join.has_value());  // used once

  // The join state follows what the streamer says.
  press(state, StreamReported{
                   StreamChanged{state.stream.ticket,
                                 STREAM_STATUS_RUNNING,
                                 std::nullopt,
                                 {ports::VOLUME_ID_CAPTURES, "/c/logcat-2.log"},
                                 JOIN_STATE_GAP}});
  CHECK(state.stream.joinState == JOIN_STATE_GAP);

  // A stream started by hand later joins nothing.
  press(state, StreamStopPressed{});
  press(state, StreamReported{
                   StreamChanged{state.stream.ticket,
                                 STREAM_STATUS_STOPPED,
                                 std::nullopt,
                                 {ports::VOLUME_ID_CAPTURES, "/c/logcat-2.log"},
                                 JOIN_STATE_GAP}});
  cmds = press(state, StreamStartPressed{});
  const auto* const again = commanded<StartStream>(cmds);
  REQUIRE(again != nullptr);
  CHECK_FALSE(again->join.has_value());
  CHECK(state.stream.joinState == JOIN_STATE_NONE);
}

TEST_CASE("A fork joins at once when the device is ready already") {
  AppState state;
  list(state, {ready("R8YL70ED51F"), ready("other")});
  const auto cmds = apply(state, ForkArrived{ticket(), true});
  REQUIRE(commanded<StartStream>(cmds) != nullptr);
}

TEST_CASE("A fork whose device is not ready opens the capture as a file") {
  AppState state;
  apply(state, ForkArrived{ticket(), true});
  const auto cmds = press(
      state,
      DevicesListed{DeviceList{
          {{"R8YL70ED51F", ports::DEVICE_STATUS_OFFLINE}, ready("x")}, {}}});

  CHECK(commanded<StartStream>(cmds) == nullptr);
  REQUIRE(opened(cmds).size() == 1U);
  CHECK(opened(cmds).front() == source());
  CHECK(state.forkNote.value_or("").find("not ready") != std::string::npos);
  CHECK_FALSE(state.stream.join.has_value());
}

TEST_CASE("A fork waits through an empty list of devices") {
  AppState state;
  apply(state, ForkArrived{ticket(), true});
  CHECK(press(state, DevicesListed{DeviceList{{}, {}}}).empty());
  CHECK(state.stream.join.has_value());
}

// The ticket of the days that the commands ask for, or none.
std::optional<uint64_t> daysAsked(const std::vector<Cmd>& i_cmds) {
  for (const Cmd& cmd : i_cmds) {
    if (const auto* const post = std::get_if<PostRequest>(&cmd)) {
      if (const auto* const ask = std::get_if<ListDays>(&post->request)) {
        return ask->ticket;
      }
    }
  }
  return std::nullopt;
}

TEST_CASE("A fork has the time filter of the other window") {
  AppState state;
  const auto cmds = apply(state, ForkArrived{ticket(), false});
  const auto asked = daysAsked(cmds);
  REQUIRE(asked.has_value());

  // The load has just begun, so the log has no day yet.
  const auto given =
      apply(state, EngineEvent{DaysListed{state.run, asked.value_or(0U), {}}});
  REQUIRE(given.size() == 1U);
  const auto* const post = std::get_if<PostRequest>(&given.front());
  REQUIRE(post != nullptr);
  CHECK(post->origin == REQUEST_ORIGIN_TIME);
  const auto* const layer = std::get_if<SetLayer>(&post->request);
  REQUIRE(layer != nullptr);
  CHECK(layer->layer == LAYER_TIME);
  REQUIRE(layer->filters.size() == 1U);
  CHECK(layer->filters.front().when.time == ticket().time);
}

TEST_CASE("A fork of a stream keeps the time filter until its log loads") {
  AppState state;
  list(state, {ready("R8YL70ED51F")});
  CHECK_FALSE(daysAsked(apply(state, ForkArrived{ticket(), true})).has_value());
  const auto cmds =
      press(state, StreamReported{StreamChanged{
                       state.stream.ticket,
                       STREAM_STATUS_STARTING,
                       std::nullopt,
                       {ports::VOLUME_ID_CAPTURES, "/c/logcat-2.log"},
                       JOIN_STATE_JOINED}});
  CHECK(opened(cmds).size() == 1U);
  CHECK(daysAsked(cmds).has_value());
}

TEST_CASE("The time filter of a fork is not for another log") {
  AppState state;
  apply(state, ForkArrived{ticket(), true});  // waits for the device
  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
  CHECK_FALSE(daysAsked(apply(state, ToFiles{FilesOpenPressed{}})).has_value());
  CHECK_FALSE(state.time.carried.has_value());
}

TEST_CASE("A fork whose capture cannot be checked says why") {
  AppState state;
  apply(state, ForkFailed{base::Error{base::ERROR_CODE_NOT_FOUND, "gone"}});
  CHECK(state.forkNote.value_or("").find("gone") != std::string::npos);
}

}  // namespace
}  // namespace iv::logcat
