// The parts of the settings page of a window: Appearance, and a part for each
// plugin with options, with what the commands of the page do to them.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../io/FakeReactor.h"
#include "AppearancePart.h"
#include "LogcatPart.h"
#include "PluginTestSupport.h"
#include "SettingsPageEffects.h"
#include "WindowPlugins.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/ports/Executor.h"

namespace iv::apps {
namespace {

using options::OptionId;
using options::OptionValue;

class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

// The plugin "rec" with two options, and "plain" with none. rec prints each
// change.
void writePlugins(const plugin::TempFolder& i_root) {
  i_root.write("rec/plugin.toml",
               "name = \"rec\"\ntitle = \"Recorder\"\nentry_point = "
               "\"main.lua\"\nfiles = [\"main.lua\"]\n");
  i_root.write("rec/main.lua", R"(
plugin.registerOption{ key = "bitrate", type = "integer", default = 8,
  title = "Video bit rate", min = 1, max = 40 }
plugin.registerOption{ key = "audio", type = "boolean", default = false,
  title = "Audio" }
options.onChanged(function(key, value)
  print("changed " .. key .. " " .. tostring(value))
end)
)");
  i_root.write("plain/plugin.toml",
               "name = \"plain\"\nentry_point = \"main.lua\"\nfiles = "
               "[\"main.lua\"]\n");
  i_root.write("plain/main.lua", "");
}

class Rig {
 public:
  Rig()
      : router(looper, reactor, io::Executors{inlined, inlined}),
        hub(router),
        plugins({root.path()}, hub,
                {.serial = [] { return std::optional<std::string>(); },
                 .wake = [] {},
                 .redrawWithin = {},
                 .packCache = {}},
                nullptr) {}

  // The last line of the log of a plugin.
  std::string lastLine(const std::string& i_name) {
    for (const auto& plugin : plugins.host().plugins()) {
      if (plugin->manifest().name == i_name) {
        return plugin->log().lines().back().text;
      }
    }
    return {};
  }

  // Written before the plugins load.
  plugin::TempFolder root;
  bool written = (writePlugins(root), true);
  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router;
  adbdevicejobs::AdbDeviceJobsHub hub;
  WindowPlugins plugins;
};

std::vector<std::string> partIds(const options::OptionCatalog& i_catalog) {
  std::vector<std::string> ids;
  for (const options::OptionPart& part : i_catalog.parts()) {
    ids.push_back(part.id);
  }
  return ids;
}

}  // namespace

TEST_CASE("AppearancePart: the theme of the menu bar, or System") {
  std::optional<std::string> theme;
  std::vector<std::optional<std::string>> picks;
  const options::OptionPart part =
      AppearancePart::make([&theme] { return theme; },
                           [&picks](std::optional<std::string> i_name) {
                             picks.push_back(std::move(i_name));
                           });
  CHECK(part.id == "appearance");
  REQUIRE(part.entries.size() == 1U);
  const options::OptionEntry& entry = part.entries.front();
  CHECK(entry.spec.choices.front().value == "system");
  CHECK(entry.spec.choices.front().label == "System");
  CHECK(entry.spec.choices.size() == 1U + ui::PALETTES.size());
  CHECK(entry.read() == OptionValue{std::string("system")});
  theme = "stone-light";
  CHECK(entry.read() == OptionValue{std::string("stone-light")});

  REQUIRE(entry.write(std::string("graphite-dark")));
  REQUIRE(entry.write(std::string("system")));
  entry.reset();
  CHECK(picks == std::vector<std::optional<std::string>>{
                     "graphite-dark", std::nullopt, std::nullopt});
}

TEST_CASE(
    "LogcatPart: lines from 1 to 10 for each view, borders, recent values") {
  logcat::AppState state;
  const auto read = [&state]() -> const logcat::AppState& { return state; };
  const auto send = [&state](const logcat::AppMsg& i_msg) {
    state = logcat::AppUpdate::apply(std::move(state), i_msg).state;
  };
  const logcat::MaxLinesOfViews& lines = state.maxLines;
  options::OptionCatalog catalog;
  catalog.setParts({LogcatPart::make(
      std::array{logcat::LOG_VIEW_KIND_PAGE, logcat::LOG_VIEW_KIND_WIDGET},
      read, send)});
  const OptionId page{"logcat", "pageMaxLines"};
  const OptionId widget{"logcat", "widgetMaxLines"};
  REQUIRE(catalog.write(page, int64_t{10}));
  REQUIRE(catalog.write(widget, int64_t{3}));
  CHECK(lines == logcat::MaxLinesOfViews{10U, 3U});
  CHECK(catalog.find(page)->read() == OptionValue{int64_t{10}});

  CHECK(catalog.write(page, int64_t{0}).error() == "Must be from 1 to 10");
  CHECK(catalog.write(page, int64_t{11}).error() == "Must be from 1 to 10");
  CHECK(lines == logcat::MaxLinesOfViews{10U, 3U});
  catalog.reset(page);
  CHECK(lines == logcat::MaxLinesOfViews{1U, 3U});

  const OptionId borders{"logcat", "tableBorders"};
  CHECK(catalog.find(borders)->read() == OptionValue{false});
  REQUIRE(catalog.write(borders, true));
  CHECK(state.tableBorders);
  CHECK_FALSE(catalog.write(borders, int64_t{1}));
  catalog.reset(borders);
  CHECK_FALSE(state.tableBorders);

  const OptionId recent{"logcat", "recentValues"};
  CHECK(catalog.find(recent)->read() == OptionValue{true});
  REQUIRE(catalog.write(recent, false));
  CHECK_FALSE(state.filters.keepsRecent);
  catalog.reset(recent);
  CHECK(state.search.keepsRecent);

  // An app without the widget.
  CHECK(LogcatPart::make(std::array{logcat::LOG_VIEW_KIND_PAGE}, read, send)
            .entries.size() == 3U);
}

TEST_CASE("WindowPlugins: the app parts, then each plugin with options") {
  Rig rig;
  CHECK(partIds(rig.plugins.catalog()) == std::vector<std::string>{"rec"});
  rig.plugins.setAppParts(
      {AppearancePart::make([] { return std::optional<std::string>(); },
                            [](const std::optional<std::string>&) {})});
  CHECK(rig.plugins.appPartCount() == 1U);
  CHECK(partIds(rig.plugins.catalog()) ==
        std::vector<std::string>{"appearance", "rec"});
  CHECK(rig.plugins.catalog().parts()[1].title == "Recorder");
}

TEST_CASE("WindowPlugins: a write of the page keeps it and runs onChanged") {
  Rig rig;
  const options::OptionCatalog& catalog = rig.plugins.catalog();
  REQUIRE(catalog.write({"rec", "bitrate"}, int64_t{12}));
  CHECK(rig.lastLine("rec") == "changed bitrate 12");
  CHECK(catalog.find({"rec", "bitrate"})->read() == OptionValue{int64_t{12}});
  CHECK(catalog.write({"rec", "bitrate"}, int64_t{99}).error() ==
        "Must be from 1 to 40");

  catalog.reset({"rec", "bitrate"});
  CHECK(rig.lastLine("rec") == "changed bitrate 8");
  CHECK(catalog.find({"rec", "bitrate"})->read() == OptionValue{int64_t{8}});
}

TEST_CASE("WindowPlugins: a plugin that is off shows no options") {
  Rig rig;
  rig.plugins.setOff("rec", true);
  CHECK(rig.plugins.catalog().parts().empty());
  const std::vector<settingspage::PluginRow> rows = rig.plugins.pluginRows();
  REQUIRE(rows.size() == 2U);
  CHECK(rows[0].name == "plain");
  CHECK(rows[0].state == settingspage::PLUGIN_ROW_STATE_RUNNING);
  CHECK(rows[0].title == "plain");
  CHECK(rows[1].name == "rec");
  CHECK(rows[1].state == settingspage::PLUGIN_ROW_STATE_OFF);
  CHECK(rows[1].log != nullptr);
  rig.plugins.setOff("rec", false);
  CHECK(partIds(rig.plugins.catalog()) == std::vector<std::string>{"rec"});
}

TEST_CASE("WindowPlugins: a plugin that failed shows its error") {
  Rig rig;
  rig.root.write("plain/main.lua", "error('broke')");
  rig.plugins.reload();
  const std::vector<settingspage::PluginRow> rows = rig.plugins.pluginRows();
  REQUIRE(rows.size() == 2U);
  CHECK(rows[0].state == settingspage::PLUGIN_ROW_STATE_FAILED);
  CHECK(rows[0].error.find("main.lua:1: broke") != std::string::npos);
}

TEST_CASE("SettingsPageEffects: the commands reach the plugins") {
  Rig rig;
  SettingsPageEffects effects(rig.plugins);
  std::vector<settingspage::SettingsPageMsg> sent;
  const mvu::Dispatch<settingspage::SettingsPageMsg> dispatch(
      [&sent](settingspage::SettingsPageMsg i_msg) {
        sent.push_back(std::move(i_msg));
      });
  effects.run(
      settingspage::WriteOption{
          .option = {"rec", "audio"}, .value = true, .text = "true"},
      dispatch);
  CHECK(rig.lastLine("rec") == "changed audio true");
  effects.run(settingspage::ResetOption{{"rec", "audio"}}, dispatch);
  CHECK(rig.lastLine("rec") == "changed audio false");
  // A plugin that is gone: the field stays red, with why.
  effects.run(
      settingspage::WriteOption{
          .option = {"gone", "audio"}, .value = true, .text = "true"},
      dispatch);
  REQUIRE(sent.size() == 1U);
  const auto* const refused =
      std::get_if<settingspage::OptionRefused>(&sent[0]);
  REQUIRE(refused != nullptr);
  CHECK(refused->refused.reason == "No such option");
  effects.run(settingspage::SwitchPlugin{.name = "rec", .off = true}, dispatch);
  CHECK(rig.plugins.pluginRows()[1].state ==
        settingspage::PLUGIN_ROW_STATE_OFF);
  effects.run(settingspage::ReloadPlugins{}, dispatch);
  CHECK(rig.plugins.pluginRows()[1].state ==
        settingspage::PLUGIN_ROW_STATE_OFF);
}

TEST_CASE("WindowPlugins: the page that a plugin asks for, once") {
  Rig rig;
  rig.root.write("plain/main.lua", R"(
plugin.registerRailPage{ id = "apps", title = "Apps", icon = "package",
  build = function(page) end }
plugin.onStart(function() plugin.showRailPage("apps") end)
)");
  rig.plugins.reload();
  CHECK_FALSE(rig.plugins.takeWantedPage());
  rig.plugins.tick();
  const integrated::PluginPageRef apps{.plugin = "plain", .id = "apps"};
  CHECK(rig.plugins.takeWantedPage() == apps);
  CHECK_FALSE(rig.plugins.takeWantedPage());
  // A plugin that loads again wants no page of its old run.
  rig.plugins.reload();
  rig.plugins.tick();
  rig.plugins.setOff("plain", true);
  CHECK_FALSE(rig.plugins.takeWantedPage());
}

}  // namespace iv::apps
