// The declared files of plugin API 2: assets.read and dev.push.
#include <catch2/catch_test_macros.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "LuaTestSupport.h"

namespace iv::plugin {

using test::Calls;
using test::has;

namespace {

// An asset that the test makes ready, or fails.
class FakeAsset final : public AssetJob {
 public:
  void ready(std::string i_text) {
    m_data = base::MemorySource::ofText(i_text);
    m_status = ASSET_STATUS_READY;
  }
  void fail(const AssetStatus i_status) { m_status = i_status; }

  AssetStatus status() const override { return m_status; }
  std::shared_ptr<const base::ByteSource> data() const override {
    return m_data;
  }

 private:
  AssetStatus m_status = ASSET_STATUS_LOADING;
  std::shared_ptr<const base::ByteSource> m_data;
};

// The assets of the test, by path. One that it does not have is not found.
class FakeAssets final : public AssetSource {
 public:
  std::map<std::string, std::shared_ptr<FakeAsset>> assets;
  std::vector<std::string> opened;

  FakeAsset& add(const std::string& i_path) {
    auto& asset = assets[i_path];
    asset = std::make_shared<FakeAsset>();
    return *asset;
  }
  std::shared_ptr<AssetJob> open(const std::filesystem::path& /*i_folder*/,
                                 const std::string& i_path) override {
    opened.push_back(i_path);
    const auto found = assets.find(i_path);
    if (found == assets.end()) {
      return std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
    }
    return found->second;
  }
};

// A plugin that declares assets, and the source that it reads them from.
struct WithAssets {
  FakeAssets source;  // outlives the plugin
  std::unique_ptr<test::Loaded> loaded;
};

std::unique_ptr<WithAssets> loadWith(const std::string& i_script,
                                     std::vector<std::string> i_assets) {
  auto out = std::make_unique<WithAssets>();
  out->loaded = std::make_unique<test::Loaded>();
  test::Loaded& loaded = *out->loaded;
  loaded.folder.write("panel.lua", i_script);
  Limits limits;
  limits.clock = loaded.clock.function();
  Manifest manifest;
  manifest.id = "assets";
  manifest.api = 2U;
  manifest.assets = std::move(i_assets);
  loaded.scene.resize(1U);
  loaded.plugin = LuaPlugin::load(
      manifest, loaded.folder.path(), limits,
      {.slot = 0U, .scene = &loaded.scene, .assets = &out->source});
  return out;
}

}  // namespace

TEST_CASE("Assets: API 1 has no assets and no dev.push") {
  const auto loaded = test::load(R"(
    assert(assets == nil)
    panel.add(ui.IconButton{ icon = "play", text = "x",
      onPressed = function(dev) assert(dev.push == nil) end })
  )",
                                 1U);
  test::press(*loaded);
  CHECK(loaded->error().empty());
}

TEST_CASE("Assets: read gives the bytes of a declared file") {
  const auto with = loadWith(R"(
    task.spawn(function() dev.shell(assets.read("data/keys.txt")) end)
  )",
                             {"data/keys.txt"});
  with->source.add("data/keys.txt").ready("KEY_A 30");
  with->loaded->tick();
  CHECK(with->loaded->error().empty());
  CHECK(with->source.opened == std::vector<std::string>{"data/keys.txt"});
  CHECK(with->loaded->device.calls == Calls{"shell KEY_A 30"});
}

TEST_CASE("Assets: read waits for a file that loads") {
  const auto with = loadWith(R"(
    task.spawn(function() dev.shell("got " .. assets.read("k")) end)
  )",
                             {"k"});
  FakeAsset& asset = with->source.add("k");
  with->loaded->ticks(3U);
  CHECK(with->loaded->device.calls.empty());
  // The page fetches it: the host looks again soon.
  const auto wake = with->loaded->plugin->nextWake();
  REQUIRE(wake.has_value());
  CHECK(*wake - *with->loaded->clock.now <= std::chrono::milliseconds(50));
  asset.ready("abc");
  with->loaded->tick();
  CHECK(with->loaded->device.calls == Calls{"shell got abc"});
}

TEST_CASE("Assets: read gives the reason when a file does not come") {
  const auto with = loadWith(R"(
    task.spawn(function()
      for _, name in ipairs({ "gone", "broken", "big" }) do
        local bytes, why = assets.read(name)
        dev.shell(tostring(bytes) .. " " .. why)
      end
    end)
  )",
                             {"gone", "broken", "big"});
  with->source.add("broken").fail(ASSET_STATUS_FAILED);
  with->source.add("big").ready(std::string((size_t{1} << 20U) + 1U, 'x'));
  with->loaded->tick();
  CHECK(with->loaded->error().empty());
  CHECK(with->loaded->device.calls == Calls{"shell nil not found",
                                            "shell nil failed",
                                            "shell nil too large"});
}

TEST_CASE("Assets: a file that is not declared is an error") {
  const auto with = loadWith(R"(
    task.spawn(function() assets.read("secret.txt") end)
  )",
                             {"k"});
  with->loaded->tick();
  CHECK(has(with->loaded->error(),
            "assets.read: \"secret.txt\" is not in the assets of plugin.toml"));
  CHECK(with->source.opened.empty());
}

TEST_CASE("Assets: read waits, so it works only in a task") {
  const auto with = loadWith(R"(
    assets.read("k")
  )",
                             {"k"});
  CHECK(has(with->loaded->error(), "assets.read can wait only in a task"));
}

TEST_CASE("Assets: push copies a file, and waits for the device") {
  const auto with = loadWith(R"(
    task.spawn(function()
      dev.shell("pushed " .. tostring(dev.push("bin/tool", "/data/local/tmp/t")))
      dev.shell("pushed " ..
        tostring(dev.push("bin/tool", "/data/local/tmp/u", { mode = "755" })))
    end)
  )",
                             {"bin/tool"});
  with->source.add("bin/tool").ready("ELF");
  test::Loaded& loaded = *with->loaded;
  loaded.tick();
  REQUIRE(loaded.device.jobs.size() == 1U);
  CHECK(loaded.device.jobs[0]->bytes == "ELF");
  CHECK(loaded.device.jobs[0]->path == "/data/local/tmp/t");
  CHECK(loaded.device.jobs[0]->mode == 0644U);
  loaded.tick();
  CHECK(loaded.device.calls == Calls{"push /data/local/tmp/t 644"});

  loaded.device.jobs[0]->end(JOB_STATUS_OK);
  loaded.tick();
  REQUIRE(loaded.device.jobs.size() == 2U);
  CHECK(loaded.device.jobs[1]->mode == 0755U);
  loaded.device.jobs[1]->end(JOB_STATUS_OK);
  loaded.tick();
  CHECK(loaded.error().empty());
  CHECK(loaded.device.calls ==
        Calls{"push /data/local/tmp/t 644", "shell pushed true",
              "push /data/local/tmp/u 755", "shell pushed true"});
}

TEST_CASE("Assets: push gives the reason of a copy that fails") {
  const auto with = loadWith(R"(
    task.spawn(function()
      local ok, why, message = dev.push("k", "/system/k")
      dev.shell(tostring(ok) .. " " .. why .. " " .. message)
      ok, why = dev.push("k", "/x")
      dev.shell(tostring(ok) .. " " .. why)
      ok, why = dev.push("none", "/x")
      dev.shell(tostring(ok) .. " " .. why)
    end)
  )",
                             {"k", "none"});
  with->source.add("k").ready("1");
  test::Loaded& loaded = *with->loaded;
  loaded.tick();
  loaded.device.jobs.at(0)->end(JOB_STATUS_FAILED, "Read-only file system");
  loaded.tick();
  loaded.device.jobs.at(1)->end(JOB_STATUS_NO_DEVICE);
  loaded.tick();
  CHECK(loaded.error().empty());
  CHECK(loaded.device.calls ==
        Calls{"push /system/k 644", "shell nil failed Read-only file system",
              "push /x 644", "shell nil no device", "shell nil not found"});
}

TEST_CASE("Assets: push with no mirror gives no device") {
  const auto with = loadWith(R"(
    task.spawn(function()
      local ok, why = dev.push("k", "/x")
      dev.shell(tostring(ok) .. " " .. why)
    end)
  )",
                             {"k"});
  with->source.add("k").ready("1");
  with->loaded->tick(false);
  CHECK(with->loaded->device.calls == Calls{"shell nil no device"});
  CHECK(with->source.opened.empty());
}

TEST_CASE("Assets: push refuses a mode that is not octal") {
  for (const char* const mode : {"9", "888", "12345", "abc"}) {
    const auto with = loadWith(std::string(R"(
      task.spawn(function() dev.push("k", "/x", { mode = ")") +
                                   mode +
                                   R"(" }) end)
    )",
                               {"k"});
    with->loaded->tick();
    INFO(mode);
    CHECK(has(with->loaded->error(),
              "dev.push: mode must be 3 or 4 octal digits"));
  }
}

}  // namespace iv::plugin
