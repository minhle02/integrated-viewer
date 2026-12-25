// The plugins' window over the picture, as the scrcpy apps share it: whether
// the panel is open is kept between runs.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <string>

#include "MemoryKvBackend.h"
#include "PanelOverlay.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/host/PanelSettings.h"

namespace iv::scrcpy {
namespace {

// An overlay with no plugins over a store. The area is empty, so the panel is
// never drawn, but the overlay still sees whether it is open.
class Harness {
 public:
  explicit Harness(const std::string& i_text = "")
      : m_store(open(m_backend, i_text)),
        m_overlay({}, mvu::Dispatch<MirrorMsg>([](const MirrorMsg&) {}),
                  m_inbox, &m_store, plugin::PanelSettings::SECOND_SECTION) {
    ImGui::CreateContext();
  }
  Harness(const Harness&) = delete;
  Harness& operator=(const Harness&) = delete;
  ~Harness() { ImGui::DestroyContext(); }

  void frame(const bool i_open) {
    m_overlay.draw({},
                   {.enabled = false,
                    .panelOpen = i_open,
                    .overlayShown = true,
                    .displayWidth = 0U,
                    .displayHeight = 0U},
                   ui::Look{});
  }

  // The text of the section, as written to the backend.
  std::string text() {
    m_store.flush();
    return m_backend.texts["plugins.panel-2"];
  }

  kvstorage::Store& store() { return m_store; }

 private:
  static kvstorage::Store open(kvstorage::MemoryKvBackend& o_backend,
                               const std::string& i_text) {
    if (!i_text.empty()) {
      o_backend.texts["plugins.panel-2"] = i_text;
    }
    return kvstorage::Store::open(o_backend);
  }

  kvstorage::MemoryKvBackend m_backend;
  kvstorage::Store m_store;
  ExecInbox m_inbox;
  PanelOverlay m_overlay;
};

}  // namespace

TEST_CASE("PanelOverlay: a mirror starts with the panel as the section says") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] = "open = true\n";
  const auto store = kvstorage::Store::open(backend);
  CHECK(PanelOverlay::startState(&store, plugin::PanelSettings::SECTION)
            .panelOpen);
  CHECK_FALSE(
      PanelOverlay::startState(&store, plugin::PanelSettings::SECOND_SECTION)
          .panelOpen);
  CHECK_FALSE(PanelOverlay::startState(nullptr, plugin::PanelSettings::SECTION)
                  .panelOpen);
  // The rest of the state is the one given.
  MirrorState start;
  start.takesBuiltIn = false;
  CHECK_FALSE(
      PanelOverlay::startState(&store, plugin::PanelSettings::SECTION, start)
          .takesBuiltIn);
}

TEST_CASE("PanelOverlay: the first frame writes nothing") {
  Harness harness;
  harness.frame(true);
  CHECK(harness.text().empty());
}

TEST_CASE("PanelOverlay: each change of the panel is written to its section") {
  Harness harness("open = true\n");
  harness.frame(true);
  harness.frame(true);
  CHECK(harness.text() == "open = true\n");
  harness.frame(false);
  CHECK_FALSE(plugin::PanelSettings::readOpen(
      &harness.store(), plugin::PanelSettings::SECOND_SECTION));
  CHECK(harness.text().find("open = false") != std::string::npos);
  harness.frame(true);
  CHECK(plugin::PanelSettings::readOpen(&harness.store(),
                                        plugin::PanelSettings::SECOND_SECTION));
}

}  // namespace iv::scrcpy
