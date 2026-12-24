#include <array>
#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "HandOver.h"
#include "IntegratedEffects.h"
#include "MemoryKvBackend.h"
#include "ThemeSettings.h"
#include "iv/kvstorage/Store.h"
#include "iv/ui/Theme.h"

namespace iv::apps {
namespace {

// A feature that the test sets up, and that keeps what it was sent.
class FakeLink final : public WidgetLink {
 public:
  bool active() const override { return isActive; }
  std::optional<std::string> chosen() const override { return device; }
  bool hasReady(const std::string& i_serial) const override {
    return ready == i_serial;
  }
  void choose(const std::string& i_serial) override {
    ++chooses;
    // As a feature does: it takes the device at its next step.
    device = i_serial;
  }
  void stop() override {
    ++stops;
    isActive = false;
  }
  bool lost() const override { return false; }
  void start() override {}

  bool isActive = false;
  std::optional<std::string> device;
  std::string ready;
  uint32_t chooses = 0U;
  uint32_t stops = 0U;
};

class FakeDevices final : public ports::DeviceService {
 public:
  void watch(ports::DeviceListener& /*i_listener*/) override {}
  void unwatch(ports::DeviceListener& /*i_listener*/) override {}
  void retry() override { ++retries; }
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, "none"});
  }
  uint32_t retries = 0U;
};

struct Rig {
  std::array<FakeLink, integrated::WIDGET_MAX> links;
  std::array<WidgetLink*, integrated::WIDGET_MAX> pointers{&links[0], &links[1],
                                                           &links[2]};
  integrated::IntegratedState state;
  std::vector<integrated::IntegratedMsg> sent;
  mvu::Dispatch<integrated::IntegratedMsg> dispatch{
      [this](integrated::IntegratedMsg i_msg) {
        sent.push_back(std::move(i_msg));
      }};

  void run() { HandOver::run(state, pointers, dispatch); }
};

}  // namespace

TEST_CASE("HandOver: a widget that can take the device gets it, once") {
  Rig rig;
  rig.state.chosen = "R1";
  for (FakeLink& link : rig.links) {
    link.ready = "R1";
  }
  rig.run();
  for (const FakeLink& link : rig.links) {
    CHECK(link.chooses == 1U);
    CHECK(link.device == std::optional<std::string>("R1"));
  }
  // The next frame sends nothing: each feature took what it was sent.
  rig.run();
  for (const FakeLink& link : rig.links) {
    CHECK(link.chooses == 1U);
  }
}

TEST_CASE("HandOver: nothing goes before a device is chosen") {
  Rig rig;
  rig.links[0].ready = "R1";
  rig.run();
  CHECK(rig.links[0].chooses == 0U);
}

TEST_CASE("HandOver: an active widget does not get a device") {
  Rig rig;
  rig.state.chosen = "R2";
  rig.links[1].isActive = true;
  rig.links[1].device = "R1";
  rig.links[1].ready = "R2";
  rig.run();
  CHECK(rig.links[1].chooses == 0U);
  // It gets it when it stops.
  rig.links[1].isActive = false;
  rig.run();
  CHECK(rig.links[1].chooses == 1U);
  CHECK(rig.links[1].device == std::optional<std::string>("R2"));
}

TEST_CASE("HandOver: a widget that does not know the device yet waits") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.links[2].ready = "";
  rig.run();
  CHECK(rig.links[2].chooses == 0U);
  rig.links[2].ready = "R1";
  rig.run();
  CHECK(rig.links[2].chooses == 1U);
}

TEST_CASE("HandOver: a widget that has the device already gets nothing") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.links[0].ready = "R1";
  rig.links[0].device = "R1";
  rig.run();
  CHECK(rig.links[0].chooses == 0U);
}

TEST_CASE(
    "HandOver: the device bar is told only of a change of the active set") {
  Rig rig;
  rig.run();
  CHECK(rig.sent.empty());

  rig.links[1].isActive = true;
  rig.run();
  REQUIRE(rig.sent.size() == 1U);
  const auto* const changed =
      std::get_if<integrated::WidgetsChanged>(&rig.sent[0]);
  REQUIRE(changed != nullptr);
  CHECK(changed->active.to_ulong() == 0b010U);

  // The device bar has taken it in: nothing more to tell.
  rig.state.active = changed->active;
  rig.run();
  CHECK(rig.sent.size() == 1U);

  rig.links[1].isActive = false;
  rig.run();
  CHECK(rig.sent.size() == 2U);
}

TEST_CASE("IntegratedEffects: stopping goes to the widgets that are active") {
  Rig rig;
  FakeDevices devices;
  IntegratedEffects effects(rig.pointers, devices, nullptr);
  rig.links[0].isActive = true;
  rig.links[2].isActive = true;
  integrated::WidgetSet which;
  which.set(integrated::WIDGET_SCRCPY);
  which.set(integrated::WIDGET_TERMINAL);
  effects.run(integrated::StopWidgets{which}, rig.dispatch);
  CHECK(rig.links[0].stops == 1U);
  CHECK(rig.links[1].stops == 0U);  // not active
  CHECK(rig.links[2].stops == 0U);  // not asked
}

TEST_CASE("IntegratedEffects: one retry is for all three widgets") {
  Rig rig;
  FakeDevices devices;
  IntegratedEffects effects(rig.pointers, devices, nullptr);
  effects.run(integrated::RetryDevices{}, rig.dispatch);
  CHECK(devices.retries == 1U);
}

TEST_CASE("IntegratedEffects: a theme picked is kept in the settings") {
  Rig rig;
  FakeDevices devices;
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  IntegratedEffects effects(rig.pointers, devices, &store);
  effects.run(integrated::KeepTheme{"stone-light"}, rig.dispatch);
  CHECK(ThemeSettings::read(&store) ==
        std::optional<ui::ThemeId>(ui::THEME_ID_STONE_LIGHT));
}

TEST_CASE("IntegratedEffects: System removes the theme from the settings") {
  Rig rig;
  FakeDevices devices;
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  IntegratedEffects effects(rig.pointers, devices, &store);
  effects.run(integrated::KeepTheme{"stone-light"}, rig.dispatch);
  effects.run(integrated::KeepTheme{}, rig.dispatch);
  CHECK_FALSE(ThemeSettings::read(&store).has_value());
}

TEST_CASE("IntegratedEffects: a theme is kept nowhere without settings") {
  Rig rig;
  FakeDevices devices;
  IntegratedEffects effects(rig.pointers, devices, nullptr);
  effects.run(integrated::KeepTheme{"stone-light"}, rig.dispatch);
  CHECK(rig.sent.empty());
}

}  // namespace iv::apps
