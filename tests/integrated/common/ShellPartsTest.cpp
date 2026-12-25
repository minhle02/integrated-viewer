#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "LayoutQuestion.h"
#include "LayoutSettings.h"
#include "MemoryKvBackend.h"
#include "MirrorAlign.h"
#include "SecondDisplay.h"
#include "ShellEffects.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Store.h"

namespace iv::apps {
namespace {

// A widget that keeps the stops that it was sent.
class FakeLink final : public FeatureLink {
 public:
  bool active() const override { return isActive; }
  std::optional<std::string> chosen() const override { return std::nullopt; }
  bool hasReady(const std::string& /*serial*/) const override { return false; }
  void choose(const std::string& /*serial*/) override {}
  void stop() override {
    ++stops;
    isActive = false;
  }
  bool lost() const override { return false; }
  void start() override {}

  bool isActive = true;
  uint32_t stops = 0U;
};

scrcpy::MirrorState mirror(const std::optional<uint32_t> i_display,
                           const std::vector<uint32_t>& i_listed) {
  scrcpy::MirrorState state{.displayId = i_display};
  state.displays.reserve(i_listed.size());
  for (const uint32_t id : i_listed) {
    state.displays.push_back({id, 1080U, 1920U, std::nullopt});
  }
  return state;
}

// What SecondDisplay sends to the second mirror.
std::vector<scrcpy::MirrorMsg> secondDisplay(
    const scrcpy::MirrorState& i_first, const scrcpy::MirrorState& i_second) {
  std::vector<scrcpy::MirrorMsg> sent;
  SecondDisplay::run(
      i_first, i_second,
      mvu::Dispatch<scrcpy::MirrorMsg>([&sent](scrcpy::MirrorMsg i_msg) {
        sent.push_back(std::move(i_msg));
      }));
  return sent;
}

}  // namespace

TEST_CASE("LayoutSettings: each key gives its layout, and a write reads back") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT);
  LayoutSettings::write(store, integrated::LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK(store.getOr(kvstorage::SettingKey{"integrated.layout", "layout"},
                    std::string()) == "two-mirrors-terminal");
  LayoutSettings::write(store, integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT);
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT);
}

TEST_CASE("LayoutSettings: the new layouts have their own keys") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  const kvstorage::SettingKey key{"integrated.layout", "layout"};
  LayoutSettings::write(store, integrated::LAYOUT_TWO_MIRRORS);
  CHECK(store.getOr(key, std::string()) == "two-mirrors");
  CHECK(LayoutSettings::read(&store) == integrated::LAYOUT_TWO_MIRRORS);
  LayoutSettings::write(store, integrated::LAYOUT_TWO_MIRRORS_LOGCAT);
  CHECK(store.getOr(key, std::string()) == "two-mirrors-logcat");
  CHECK(LayoutSettings::read(&store) == integrated::LAYOUT_TWO_MIRRORS_LOGCAT);
}

TEST_CASE("LayoutSettings: an unknown key, or no store, gives the first") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  REQUIRE(store
              .set(kvstorage::SettingKey{"integrated.layout", "layout"},
                   std::string("three-mirrors"))
              .has_value());
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT);
  CHECK(LayoutSettings::read(nullptr) ==
        integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT);
}

TEST_CASE("LayoutSettings: each mirror keeps its own alignment") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  LayoutSettings::write(store, integrated::LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK(LayoutSettings::readAligns(&store) ==
        integrated::MirrorAligns{integrated::PICTURE_ALIGN_CENTER,
                                 integrated::PICTURE_ALIGN_CENTER});
  LayoutSettings::writeAlign(store, integrated::MIRROR_SECOND,
                             integrated::PICTURE_ALIGN_RIGHT);
  LayoutSettings::writeAlign(store, integrated::MIRROR_FIRST,
                             integrated::PICTURE_ALIGN_LEFT);
  CHECK(LayoutSettings::readAligns(&store) ==
        integrated::MirrorAligns{integrated::PICTURE_ALIGN_LEFT,
                                 integrated::PICTURE_ALIGN_RIGHT});
  CHECK(store.getOr(
            kvstorage::SettingKey{"integrated.layout", "second-mirror-align"},
            std::string()) == "right");
  CHECK(store.getOr(
            kvstorage::SettingKey{"integrated.layout", "first-mirror-align"},
            std::string()) == "left");
  // The layout does not change.
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_TWO_MIRRORS_TERMINAL);
}

TEST_CASE("LayoutSettings: an unknown alignment, or no store, is center") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  REQUIRE(
      store
          .set(kvstorage::SettingKey{"integrated.layout", "first-mirror-align"},
               std::string("top"))
          .has_value());
  const integrated::MirrorAligns center{integrated::PICTURE_ALIGN_CENTER,
                                        integrated::PICTURE_ALIGN_CENTER};
  CHECK(LayoutSettings::readAligns(&store) == center);
  CHECK(LayoutSettings::readAligns(nullptr) == center);
}

TEST_CASE("MirrorAlign: each alignment of the shell is the mirror's") {
  CHECK(MirrorAlign::of(integrated::PICTURE_ALIGN_LEFT) == scrcpy::ALIGN_LEFT);
  CHECK(MirrorAlign::of(integrated::PICTURE_ALIGN_CENTER) ==
        scrcpy::ALIGN_CENTER);
  CHECK(MirrorAlign::of(integrated::PICTURE_ALIGN_RIGHT) ==
        scrcpy::ALIGN_RIGHT);
}

TEST_CASE("ShellEffects: StopWidgets stops those widgets that are active") {
  std::array<FakeLink, integrated::WIDGET_MAX> links;
  links[integrated::WIDGET_TERMINAL].isActive = false;
  const std::array<FeatureLink*, integrated::WIDGET_MAX> pointers{
      &links[0], &links[1], &links[2], &links[3]};
  ShellEffects effects(pointers, nullptr);
  const mvu::Dispatch<integrated::IntegratedMsg> dispatch(
      [](const integrated::IntegratedMsg& /*msg*/) {});
  effects.run(integrated::StopWidgets{integrated::WidgetSet()
                                          .set(integrated::WIDGET_TERMINAL)
                                          .set(integrated::WIDGET_SCRCPY_2)},
              dispatch);
  CHECK(links[integrated::WIDGET_SCRCPY_2].stops == 1U);
  CHECK(links[integrated::WIDGET_TERMINAL].stops == 0U);  // not active
  CHECK(links[integrated::WIDGET_SCRCPY].stops == 0U);
  // Without settings, a layout is not kept, and nothing fails.
  effects.run(integrated::KeepLayout{integrated::LAYOUT_TWO_MIRRORS_TERMINAL},
              dispatch);
}

TEST_CASE("ShellEffects: KeepLayout keeps the layout in the settings") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  ShellEffects effects({}, &store);
  effects.run(integrated::KeepLayout{integrated::LAYOUT_TWO_MIRRORS_TERMINAL},
              mvu::Dispatch<integrated::IntegratedMsg>(
                  [](const integrated::IntegratedMsg& /*msg*/) {}));
  CHECK(LayoutSettings::read(&store) ==
        integrated::LAYOUT_TWO_MIRRORS_TERMINAL);
}

TEST_CASE("ShellEffects: KeepAlign keeps the alignment of that mirror") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  ShellEffects effects({}, &store);
  effects.run(integrated::KeepAlign{integrated::MIRROR_SECOND,
                                    integrated::PICTURE_ALIGN_LEFT},
              mvu::Dispatch<integrated::IntegratedMsg>(
                  [](const integrated::IntegratedMsg& /*msg*/) {}));
  CHECK(LayoutSettings::readAligns(&store) ==
        integrated::MirrorAligns{integrated::PICTURE_ALIGN_CENTER,
                                 integrated::PICTURE_ALIGN_LEFT});
}

TEST_CASE("SecondDisplay: it takes a display that the first does not show") {
  const auto sent =
      secondDisplay(mirror(0U, {0U, 2U}), mirror(std::nullopt, {0U, 2U}));
  REQUIRE(sent.size() == 1U);
  const auto* const chosen = std::get_if<scrcpy::DisplayChosen>(sent.data());
  REQUIRE(chosen != nullptr);
  CHECK(chosen->id == 2U);
}

TEST_CASE("SecondDisplay: with no free display, it takes none") {
  CHECK(secondDisplay(mirror(0U, {0U}), mirror(std::nullopt, {0U})).empty());
  // No list yet.
  CHECK(secondDisplay(mirror(0U, {0U, 2U}), mirror(std::nullopt, {})).empty());
}

TEST_CASE("SecondDisplay: a display chosen stays, also the first's") {
  CHECK(secondDisplay(mirror(0U, {0U, 2U}), mirror(0U, {0U, 2U})).empty());
  CHECK(secondDisplay(mirror(0U, {0U, 2U}), mirror(5U, {0U, 2U})).empty());
}

TEST_CASE("LayoutQuestion: names the mirror, and its display") {
  scrcpy::MirrorState second = mirror(2U, {0U, 2U});
  second.displays[1].device = "HWC display 1";
  CHECK(LayoutQuestion::of(
            integrated::WidgetSet().set(integrated::WIDGET_SCRCPY_2),
            mirror(0U, {0U, 2U}), second) ==
        "Changing the layout will stop Mirror 2 on HWC display 1 (Display 2). "
        "Are you sure?");
  // A display that the device does not name, and one that it does not list.
  CHECK(LayoutQuestion::of(
            integrated::WidgetSet().set(integrated::WIDGET_SCRCPY_2), {},
            mirror(7U, {0U})) ==
        "Changing the layout will stop Mirror 2 on Display 7. Are you sure?");
  CHECK(LayoutQuestion::of(
            integrated::WidgetSet().set(integrated::WIDGET_SCRCPY_2), {},
            mirror(std::nullopt, {})) ==
        "Changing the layout will stop Mirror 2. Are you sure?");
}

TEST_CASE("LayoutQuestion: names each widget that stops") {
  CHECK(LayoutQuestion::of(integrated::WidgetSet()
                               .set(integrated::WIDGET_SCRCPY)
                               .set(integrated::WIDGET_TERMINAL)
                               .set(integrated::WIDGET_SCRCPY_2),
                           mirror(0U, {}), mirror(2U, {})) ==
        "Changing the layout will stop Mirror 1 on Display 0, the terminal "
        "and Mirror 2 on Display 2. Are you sure?");
}

}  // namespace iv::apps
