#include <catch2/catch_test_macros.hpp>
#include <string>

#include "PluginTestSupport.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::plugin {
namespace {

// A plugin in a folder: its manifest, and a script with one button.
void writePlugin(const TempFolder& i_root, const std::string& i_folder,
                 const std::string& i_id,
                 const std::string& i_script =
                     "panel.add(ui.IconButton{ icon = 'mic', text = 'x' })") {
  i_root.write(
      i_folder + "/plugin.toml",
      "id = \"" + i_id + "\"\nname = \"Plugin " + i_id + "\"\napi = 1\n");
  i_root.write(i_folder + "/panel.lua", i_script);
}

std::vector<std::string> idsOf(const PluginHost& i_host) {
  std::vector<std::string> ids;
  for (const auto& plugin : i_host.plugins()) {
    ids.push_back(plugin->manifest().id);
  }
  return ids;
}

}  // namespace

TEST_CASE("PluginHost: each folder with a plugin.toml is a plugin, by name") {
  TempFolder root;
  writePlugin(root, "b", "bee");
  writePlugin(root, "a", "ay");
  root.write("notes/readme.txt", "no plugin here");
  const PluginHost host({root.path()});
  CHECK(idsOf(host) == std::vector<std::string>{"ay", "bee"});
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[0]->manifest().name == "Plugin ay");
}

TEST_CASE("PluginHost: a folder that is not there has no plugins") {
  TempFolder root;
  const PluginHost host({root.path() / "missing"});
  CHECK(host.plugins().empty());
}

TEST_CASE("PluginHost: a plugin of a later folder replaces one with its id") {
  TempFolder builtin;
  TempFolder user;
  writePlugin(builtin, "aaos", "aaos");
  writePlugin(builtin, "other", "other");
  writePlugin(user, "mine", "aaos",
              "panel.add(ui.IconButton{ icon = 'mic', text = 'mine' })");
  writePlugin(user, "extra", "extra");
  const PluginHost host({builtin.path(), user.path()});
  // The replaced plugin keeps its place.
  CHECK(idsOf(host) == std::vector<std::string>{"aaos", "other", "extra"});
  const auto& button = std::get<IconButton>(
      std::get<GridLayout>(host.plugins()[0]->root().node).cells[0]->node);
  CHECK(button.text == "mine");
}

TEST_CASE("PluginHost: a broken plugin is in the list and the others load") {
  TempFolder root;
  writePlugin(root, "a-good", "good");
  writePlugin(root, "b-script", "script", "this is not lua");
  root.write("c-manifest/plugin.toml", "api = 1\n");
  root.write("c-manifest/panel.lua", "");
  root.write("d-noentry/plugin.toml", "id = \"noentry\"\napi = 1\n");
  root.write("e-newer/plugin.toml", "id = \"newer\"\napi = 9\n");
  root.write("e-newer/panel.lua", "");
  const PluginHost host({root.path()});
  REQUIRE(host.plugins().size() == 5U);
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[1]->error().has_value());
  REQUIRE(host.plugins()[2]->error().has_value());
  // A bad manifest is named by its folder.
  CHECK(host.plugins()[2]->manifest().id == "c-manifest");
  CHECK(host.plugins()[2]->error()->message.find("id is missing") !=
        std::string::npos);
  CHECK(host.plugins()[3]->error().has_value());
  CHECK(host.plugins()[4]->error()->message.find("needs plugin API 9") !=
        std::string::npos);
}

TEST_CASE("PluginHost: reload reads the folders again") {
  TempFolder root;
  writePlugin(root, "one", "one");
  PluginHost host({root.path()});
  const uint64_t first = host.generation();
  REQUIRE(host.plugins().size() == 1U);
  writePlugin(root, "two", "two");
  writePlugin(root, "one", "one", "error('now broken')");
  host.reload();
  CHECK(host.generation() != first);
  REQUIRE(host.plugins().size() == 2U);
  CHECK(host.plugins()[0]->error().has_value());
  CHECK_FALSE(host.plugins()[1]->error().has_value());
  // And back to a good plugin.
  writePlugin(root, "one", "one");
  host.reload();
  CHECK_FALSE(host.plugins()[0]->error().has_value());
}

}  // namespace iv::plugin
