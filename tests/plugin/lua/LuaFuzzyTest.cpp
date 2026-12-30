// fuzzy.match, the matcher of names for plugins.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <string>

#include "LuaTestSupport.h"

namespace iv::plugin {

using test::Calls;
using test::has;
using test::load;

namespace {

// Runs the script in a task.
std::unique_ptr<test::Loaded> inTask(const std::string& i_script) {
  auto loaded = load("task.spawn(function()\n" + i_script + "\nend)");
  REQUIRE(loaded->error().empty());
  loaded->tick();
  return loaded;
}

}  // namespace

TEST_CASE("fuzzy.match: hits come the best first, with places from 1") {
  const auto loaded = inTask(R"(
    local names = { "xmxgxr", "none", "mgr", "mgx" }
    for _, hit in ipairs(fuzzy.match("mgr", names, 10)) do
      adbDeviceChannel.shell(names[hit.index] .. " " .. hit.distance .. " " ..
        hit.spread .. " " .. table.concat(hit.marks, ","))
    end
    adbDeviceChannel.shell(#fuzzy.match("mgr", names, 1) .. " " ..
      #fuzzy.match("", names, 10) .. " " .. #fuzzy.match("mgr", {}, 10))
  )");
  CHECK(loaded->error().empty());
  CHECK(loaded->device.calls == Calls{"shell mgr 0 0 1,2,3",
                                      "shell xmxgxr 0 2 2,4,6",
                                      "shell mgx 1 0 1,2", "shell 1 0 0"});
}

TEST_CASE("fuzzy.match: wrong arguments and places stop the plugin") {
  CHECK(has(inTask("fuzzy.match('a', { 1 }, 5)")->error(), "name 1 is not"));
  CHECK(has(inTask("fuzzy.match('a', 'b', 5)")->error(), "a list of strings"));
  CHECK(has(inTask("fuzzy.match(1, {}, 5)")->error(), "must be a string"));
  CHECK(has(inTask("fuzzy.match('a', {}, 0)")->error(), "from 1 to 1000"));
  CHECK(has(inTask("fuzzy.match('a', {})")->error(), "from 1 to 1000"));
  CHECK(has(inTask("local n = {} for i = 1, 20001 do n[i] = 'x' end "
                   "fuzzy.match('a', n, 5)")
                ->error(),
            "at most 20000"));
  CHECK(has(load("fuzzy.match('a', {}, 5)")->error(), "in a task only"));
}

TEST_CASE("fuzzy.match: 5,000 names take a few milliseconds", "[.time]") {
  const auto loaded = load(R"(
    names = {}
    for i = 1, 5000 do names[i] = "SomeServiceManager" .. i * 7919 end
    task.spawn(function() hits = fuzzy.match("srvmgr", names, 20) end)
  )");
  const auto start = std::chrono::steady_clock::now();
  loaded->tick();
  const std::chrono::duration<double, std::milli> time =
      std::chrono::steady_clock::now() - start;
  WARN("fuzzy.match of 5,000 names: " << time.count() << " ms");
  CHECK(loaded->error().empty());
}

}  // namespace iv::plugin
