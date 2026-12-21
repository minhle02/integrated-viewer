#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <variant>
#include <vector>

#include "iv/bridge/RemoteStreamer.h"
#include "iv/logcat/wire/StreamWire.h"
#include "iv/ports/ByteLink.h"

namespace iv::bridge {
namespace {

using logcat::StreamWire;

// A link that keeps what it is asked to send.
class RecordingLink final : public ports::ByteLink {
 public:
  void send(const std::span<const std::byte> i_message) override {
    sent.emplace_back(i_message.begin(), i_message.end());
  }

  std::vector<std::vector<std::byte>> sent;
};

struct Rig {
  RecordingLink link;
  int wakes = 0;
  RemoteStreamer streamer{link, [this] { ++wakes; }};

  // The request that went out at this place.
  logcat::StreamRequest sentAt(const size_t i_index) const {
    REQUIRE(i_index < link.sent.size());
    const auto decoded = StreamWire::decode(link.sent[i_index]);
    REQUIRE(decoded.has_value());
    REQUIRE(std::holds_alternative<logcat::StreamRequest>(*decoded));
    return std::get<logcat::StreamRequest>(*decoded);
  }

  void hear(const logcat::StreamEvent& i_event) {
    streamer.received(StreamWire::encode(i_event));
  }
};

logcat::StreamChanged changed(const uint64_t i_ticket,
                              const logcat::StreamStatus i_status) {
  logcat::StreamChanged event;
  event.ticket = i_ticket;
  event.status = i_status;
  return event;
}

}  // namespace

TEST_CASE("RemoteStreamer: a request is sent as a message",
          "[bridge][stream]") {
  Rig rig;
  rig.streamer.start({"emulator-5554", 3U, {}});
  rig.streamer.stop();
  rig.streamer.retry();
  REQUIRE(rig.link.sent.size() == 3U);
  const auto start = std::get<logcat::StartStream>(rig.sentAt(0U));
  CHECK(start.serial == "emulator-5554");
  CHECK(start.ticket == 3U);
  CHECK(std::holds_alternative<logcat::StopStream>(rig.sentAt(1U)));
  CHECK(std::holds_alternative<logcat::RetryDevices>(rig.sentAt(2U)));
  CHECK(rig.wakes == 0);
}

TEST_CASE("RemoteStreamer: news is drained in order, and wakes",
          "[bridge][stream]") {
  Rig rig;
  rig.hear(changed(1U, logcat::STREAM_STATUS_STARTING));
  rig.hear(changed(1U, logcat::STREAM_STATUS_RUNNING));
  CHECK(rig.wakes == 2);
  const auto events = rig.streamer.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::get<logcat::StreamChanged>(events[0]).status ==
        logcat::STREAM_STATUS_STARTING);
  CHECK(std::get<logcat::StreamChanged>(events[1]).status ==
        logcat::STREAM_STATUS_RUNNING);
  CHECK(rig.streamer.drain().empty());
}

TEST_CASE("RemoteStreamer: of the lists of devices only the newest is kept",
          "[bridge][stream]") {
  Rig rig;
  rig.hear(logcat::DeviceList{{{"old", ports::DEVICE_STATUS_READY}}, {}});
  rig.hear(changed(1U, logcat::STREAM_STATUS_RUNNING));
  rig.hear(logcat::DeviceList{{{"new", ports::DEVICE_STATUS_OFFLINE}}, {}});
  const auto events = rig.streamer.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::holds_alternative<logcat::StreamChanged>(events[0]));
  const auto& list = std::get<logcat::DeviceList>(events[1]);
  REQUIRE(list.devices.size() == 1U);
  CHECK(list.devices[0].serial == "new");
}

TEST_CASE("RemoteStreamer: what is not news ends the connection once",
          "[bridge][stream]") {
  Rig rig;
  SECTION("bytes that are not a message") {
    rig.streamer.received(std::vector<std::byte>(30U, std::byte{0x41}));
  }
  SECTION("a request, which only the app makes") {
    rig.streamer.received(StreamWire::encode(logcat::RetryDevices{}));
  }
  CHECK(rig.wakes == 1);
  const auto events = rig.streamer.drain();
  REQUIRE(events.size() == 1U);
  const auto& list = std::get<logcat::DeviceList>(events[0]);
  REQUIRE(list.error.has_value());
  CHECK(list.error.value_or(base::Error{}).message.contains("lost"));
  // Quiet from then on: nothing is sent, nothing more is heard.
  rig.streamer.retry();
  rig.hear(changed(1U, logcat::STREAM_STATUS_RUNNING));
  rig.streamer.closed("again");
  CHECK(rig.link.sent.empty());
  CHECK(rig.streamer.drain().empty());
  CHECK(rig.wakes == 1);
}

TEST_CASE("RemoteStreamer: a lost connection stops the stream that runs",
          "[bridge][stream]") {
  Rig rig;
  rig.streamer.start({"serial", 5U, {}});
  rig.hear(changed(5U, logcat::STREAM_STATUS_RUNNING));
  static_cast<void>(rig.streamer.drain());
  rig.streamer.closed("the program ended");
  const auto events = rig.streamer.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::get<logcat::DeviceList>(events[0]).error.has_value());
  const auto& stopped = std::get<logcat::StreamChanged>(events[1]);
  CHECK(stopped.ticket == 5U);
  CHECK(stopped.status == logcat::STREAM_STATUS_STOPPED);
  REQUIRE(stopped.error.has_value());
  CHECK(stopped.error.value_or(base::Error{})
            .message.contains("the program ended"));
}

TEST_CASE("RemoteStreamer: a lost connection leaves a stream that stopped",
          "[bridge][stream]") {
  Rig rig;
  rig.streamer.start({"serial", 5U, {}});
  rig.hear(changed(5U, logcat::STREAM_STATUS_STOPPED));
  static_cast<void>(rig.streamer.drain());
  rig.streamer.closed("gone");
  CHECK(rig.streamer.drain().size() == 1U);  // the list only
}

TEST_CASE("RemoteStreamer: news of an older stream does not change the newest",
          "[bridge][stream]") {
  Rig rig;
  rig.streamer.start({"serial", 1U, {}});
  rig.streamer.start({"serial", 2U, {}});
  rig.hear(changed(1U, logcat::STREAM_STATUS_STOPPED));  // the first ends
  static_cast<void>(rig.streamer.drain());
  rig.streamer.closed("gone");
  const auto events = rig.streamer.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::get<logcat::StreamChanged>(events[1]).ticket == 2U);
}

}  // namespace iv::bridge
