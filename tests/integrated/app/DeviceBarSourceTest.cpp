#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "iv/integrated/app/DeviceBarSource.h"

namespace iv::integrated {
namespace {

// A device service that tells its listeners what the test says.
class FakeDevices final : public ports::DeviceService {
 public:
  void watch(ports::DeviceListener& i_listener) override {
    listeners.push_back(&i_listener);
    ++watched;
  }
  void unwatch(ports::DeviceListener& /*i_listener*/) override {
    listeners.clear();
    ++unwatched;
  }
  void retry() override {}
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, "none"});
  }

  std::vector<ports::DeviceListener*> listeners;
  uint32_t watched = 0U;
  uint32_t unwatched = 0U;
};

}  // namespace

TEST_CASE(
    "DeviceBarSource: the newest devices go to the bar at the next poll") {
  FakeDevices devices;
  uint32_t woken = 0U;
  std::vector<IntegratedMsg> sent;
  const mvu::Dispatch<IntegratedMsg> dispatch(
      [&sent](IntegratedMsg i_msg) { sent.push_back(std::move(i_msg)); });
  {
    DeviceBarSource source(devices, [&woken] { ++woken; });
    CHECK(devices.watched == 1U);
    source.poll(dispatch);
    CHECK(sent.empty());

    devices.listeners.at(0)->devicesChanged(
        {{{"R1", ports::DEVICE_STATUS_OFFLINE}}, {}});
    devices.listeners.at(0)->devicesChanged(
        {{{"R1", ports::DEVICE_STATUS_READY}}, {}});
    CHECK(woken == 2U);
    source.poll(dispatch);
    REQUIRE(sent.size() == 1U);
    const auto* const changed = std::get_if<DevicesChanged>(&sent[0]);
    REQUIRE(changed != nullptr);
    CHECK(changed->snapshot.devices.at(0).status == ports::DEVICE_STATUS_READY);
    source.poll(dispatch);
    CHECK(sent.size() == 1U);
  }
  CHECK(devices.unwatched == 1U);
}

}  // namespace iv::integrated
