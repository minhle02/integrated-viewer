// The tasks of plugin API 2: task.spawn, task.sleep, t:await, t:cancel, the
// frame's budget, the time limit, and dev.exec that waits.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "LuaTestSupport.h"

namespace iv::plugin {

using std::chrono::milliseconds;
using test::Calls;
using test::has;
using test::load;
using test::press;

TEST_CASE("Tasks: API 1 has no task, and no dev global") {
  const auto loaded = load(R"(
    assert(task == nil)
    assert(dev == nil)
  )",
                           1U);
  CHECK(loaded->error().empty());
}

TEST_CASE("Tasks: a spawned task starts at the next tick") {
  const auto loaded = load(R"(
    task.spawn(function(a, b) dev.shell("ran " .. a .. b) end, "x", 1)
  )");
  REQUIRE(loaded->error().empty());
  CHECK(loaded->device.calls.empty());
  CHECK(loaded->plugin->taskCount() == 1U);
  CHECK(loaded->plugin->nextWake() == *loaded->clock.now);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell ran x1"});
  CHECK(loaded->plugin->taskCount() == 0U);
  CHECK_FALSE(loaded->plugin->nextWake().has_value());
}

TEST_CASE("Tasks: task.sleep waits for the clock") {
  const auto loaded = load(R"(
    task.spawn(function()
      dev.shell("a " .. task.now())
      task.sleep(100)
      dev.shell("b " .. task.now())
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell a 0"});
  CHECK(loaded->plugin->nextWake() == TimePoint{} + milliseconds(100));
  loaded->clock.advance(milliseconds(99));
  loaded->tick();
  CHECK(loaded->device.calls.size() == 1U);
  loaded->clock.advance(milliseconds(1));
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell a 0", "shell b 100"});
}

TEST_CASE("Tasks: a bad time of task.sleep stops the plugin") {
  for (const char* const time : {"-1", "'x'", "nil", "0/0"}) {
    const auto loaded = load(std::string("task.spawn(function() task.sleep(") +
                             time + ") end)");
    loaded->tick();
    CHECK(has(loaded->error(), "task.sleep: the time"));
  }
}

TEST_CASE("Tasks: t:await gives the results of the task") {
  const auto loaded = load(R"(
    local t = task.spawn(function(x)
      task.sleep(10)
      return x * 2, "ok"
    end, 21)
    task.spawn(function()
      local a, b = t:await()
      dev.shell(a .. " " .. b)
      -- A task that ended gives its results again, at once.
      local c = t:await()
      dev.shell("again " .. c .. " " .. tostring(t:done()))
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls.empty());
  loaded->clock.advance(milliseconds(10));
  loaded->tick();
  // The task that waits sees the end in the next tick, and the host is told
  // to come at once.
  CHECK(loaded->plugin->nextWake() == *loaded->clock.now);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell 42 ok", "shell again 42 true"});
}

TEST_CASE("Tasks: t:cancel closes the task's variables") {
  const auto loaded = load(R"(
    local t = task.spawn(function()
      local guard <close> = setmetatable({}, {
        __close = function() dev.shell("closed") end })
      task.sleep(1000)
      dev.shell("not reached")
    end)
    task.spawn(function()
      task.sleep(10)
      t:cancel()
      dev.shell("done " .. tostring(t:done()))
      local v, why = t:await()
      dev.shell(tostring(v) .. " " .. why)
      t:cancel()  -- a second time does nothing
    end)
  )");
  loaded->tick();
  loaded->clock.advance(milliseconds(10));
  loaded->tick();
  CHECK(loaded->device.calls ==
        Calls{"shell closed", "shell done true", "shell nil cancelled"});
  CHECK(loaded->error().empty());
  CHECK(loaded->plugin->taskCount() == 0U);
}

TEST_CASE("Tasks: a task cannot await or cancel itself") {
  for (const char* const call : {"await", "cancel"}) {
    const auto loaded = load(std::string(R"(
      local t
      t = task.spawn(function() task.sleep(1) t:)") +
                             call + R"(() end)
    )");
    loaded->tick();
    loaded->clock.advance(milliseconds(1));
    loaded->tick();
    CHECK(has(loaded->error(), std::string("a task cannot ") + call));
  }
}

TEST_CASE("Tasks: task.spawn gives nil and busy at the limit") {
  Limits limits;
  limits.tasks = 3U;
  const auto loaded = load(R"(
    task.spawn(function()
      local kept = {}
      for i = 1, 4 do
        local t, why = task.spawn(function() task.sleep(10) end)
        dev.shell(tostring(t ~= nil) .. " " .. tostring(why))
        kept[i] = t
      end
    end)
  )",
                           2U, limits);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell true nil", "shell true nil",
                                      "shell false busy", "shell false busy"});
}

TEST_CASE("Tasks: an error in a task stops the plugin, with the line") {
  const auto loaded = load(R"(
    local function inner()
      task.sleep(5)
      local x = nil
      return x.y
    end
    task.spawn(function() inner() end)
  )");
  loaded->tick();
  CHECK(loaded->error().empty());
  loaded->clock.advance(milliseconds(5));
  loaded->tick();
  CHECK(has(loaded->error(), "panel.lua:5"));
  CHECK(has(loaded->error(), "panel.lua:7"));
  CHECK(loaded->plugin->taskCount() == 0U);
  CHECK_FALSE(loaded->plugin->nextWake().has_value());
}

TEST_CASE("Tasks: the budget yields a long loop, which ends in later ticks") {
  Limits limits;
  limits.taskTime = std::chrono::seconds(60);
  const auto loaded = load(R"(
    task.spawn(function()
      local n = 0
      for i = 1, 1000000 do n = n + 1 end
      dev.shell("done " .. n)
    end)
  )",
                           2U, limits);
  *loaded->clock.step = milliseconds(1);
  loaded->tick();
  CHECK(loaded->device.calls.empty());
  CHECK(loaded->plugin->taskCount() == 1U);
  uint32_t frames = 1U;
  while (loaded->device.calls.empty() && frames < 100000U) {
    loaded->tick();
    ++frames;
  }
  CHECK(loaded->device.calls == Calls{"shell done 1000000"});
  CHECK(frames > 10U);
  CHECK(loaded->error().empty());
}

TEST_CASE("Tasks: a wait resets the time with no wait") {
  Limits limits;
  limits.taskTime = milliseconds(50);
  // Each turn of the loop runs about 20 ms of the clock, then sleeps: five
  // turns are more than the limit, but no turn is.
  const auto loaded = load(R"(
    task.spawn(function()
      for turn = 1, 5 do
        for i = 1, 10000 do end
        task.sleep(0)
      end
      dev.shell("done")
    end)
  )",
                           2U, limits);
  *loaded->clock.step = milliseconds(1);
  for (uint32_t frame = 0U; frame < 1000U && loaded->device.calls.empty();
       ++frame) {
    loaded->tick();
  }
  CHECK(loaded->error().empty());
  CHECK(loaded->device.calls == Calls{"shell done"});
}

TEST_CASE("Tasks: a handler of API 2 is a task that can wait") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function()
      dev.shell("a")
      task.sleep(20)
      dev.shell("b " .. tostring(dev.ready()))
    end })
  )");
  REQUIRE(loaded->error().empty());
  press(*loaded);
  // The handler runs at once, to its first wait.
  CHECK(loaded->device.calls == Calls{"shell a"});
  loaded->clock.advance(milliseconds(20));
  loaded->tick(false);
  CHECK(loaded->device.calls == Calls{"shell a", "shell b false"});
}

TEST_CASE("Tasks: dev.exec waits for the answer, with its time") {
  const auto loaded = load(R"(
    task.spawn(function()
      local out, why = dev.exec("getprop a")
      dev.shell("1 " .. tostring(out) .. " " .. tostring(why))
      out, why = dev.exec("sleep 9", { timeout = 2000 })
      dev.shell("2 " .. tostring(out) .. " " .. tostring(why))
      out, why = dev.exec("ls")
      dev.shell("3 " .. tostring(out) .. " " .. tostring(why))
      out, why = dev.exec("ls")
      dev.shell("4 " .. tostring(out) .. " " .. tostring(why))
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"exec getprop a"});
  CHECK_FALSE(
      loaded->plugin->finishExec({9U, EXEC_STATUS_OK, "no"}, loaded->device));
  CHECK(
      loaded->plugin->finishExec({1U, EXEC_STATUS_OK, "yes"}, loaded->device));
  CHECK(loaded->plugin->nextWake() == *loaded->clock.now);
  loaded->tick();
  loaded->plugin->finishExec({2U, EXEC_STATUS_TIMEOUT, {}}, loaded->device);
  loaded->tick();
  loaded->plugin->finishExec({3U, EXEC_STATUS_NO_DEVICE, {}}, loaded->device);
  loaded->tick();
  loaded->plugin->finishExec({4U, EXEC_STATUS_FAILED, {}}, loaded->device);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"exec getprop a", "shell 1 yes nil",
                                      "exec sleep 9", "shell 2 nil timeout",
                                      "exec ls", "shell 3 nil no device",
                                      "exec ls", "shell 4 nil failed"});
  CHECK(loaded->device.execTimes ==
        std::vector<milliseconds>{milliseconds(500), milliseconds(2000),
                                  milliseconds(500), milliseconds(500)});
}

TEST_CASE("Tasks: dev.exec of API 2 refuses a callback and a bad time") {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"dev.exec('ls', function() end)", "takes no callback in API 2"},
      {"dev.exec('ls', { timeout = 0 })", "timeout is from 1 to 10000 ms"},
      {"dev.exec('ls', { timeout = 10001 })", "timeout is from 1 to 10000 ms"},
      {"dev.exec('ls', { wait = 5 })", "wait"},
  };
  for (const auto& [code, message] : cases) {
    const auto loaded = load("task.spawn(function() " + code + " end)");
    loaded->tick();
    CHECK(has(loaded->error(), message));
    CHECK(loaded->device.calls.empty());
  }
}

TEST_CASE("Tasks: a call that waits works only in a task") {
  const auto loaded = load("task.sleep(5)");
  CHECK(has(loaded->error(), "task.sleep can wait only in a task"));
}

TEST_CASE("Tasks: stop ends every task and closes its variables") {
  const auto loaded = load(R"(
    for i = 1, 3 do
      task.spawn(function()
        local guard <close> = setmetatable({}, {
          __close = function() print("closed " .. i) end })
        task.sleep(1000)
      end)
    end
  )");
  loaded->tick();
  CHECK(loaded->plugin->taskCount() == 3U);
  loaded->plugin->stop(loaded->device);
  CHECK(loaded->plugin->taskCount() == 0U);
  CHECK(loaded->error().empty());
  CHECK_FALSE(loaded->plugin->nextWake().has_value());
}

TEST_CASE("Fingers: dev.touch of API 2 is in display pixels") {
  const auto loaded = load(R"(
    task.spawn(function()
      dev.touch("down", 500, 1000, 3)
      dev.touch("move", -5, 5000, 3)
      dev.touch("up", 999.4, 0, 3)
    end)
  )");
  loaded->tick();
  // The middle of each pixel, of a display of 1000 x 2000. A point out of the
  // display is at its edge.
  CHECK(loaded->device.calls == Calls{"touch down 0.50 0.50 3",
                                      "touch move 0.00 1.00 3",
                                      "touch up 1.00 0.00 3"});
  CHECK(loaded->error().empty());
}

TEST_CASE("Fingers: with no display, a touch is dropped") {
  const auto loaded = load(R"(
    task.spawn(function() dev.touch("down", 5, 5) end)
  )");
  loaded->display = {};
  loaded->tick();
  CHECK(loaded->device.calls.empty());
  CHECK(loaded->error().empty());
}

TEST_CASE("Fingers: a bad point or finger of API 2 is an error") {
  for (const char* const call :
       {"dev.touch('down', 'x', 5)", "dev.touch('down', 5, 0/0)",
        "dev.touch('down', 5, 5, 10)"}) {
    const auto loaded =
        load(std::string("task.spawn(function() ") + call + " end)");
    loaded->display = {};
    loaded->tick();
    CHECK_FALSE(loaded->error().empty());
  }
}

TEST_CASE("Fingers: the fingers of a plugin are those of its slot") {
  const auto loaded = load(R"(
    task.spawn(function() dev.touch("down", 0, 0, 2) end)
  )",
                           2U, {}, 3U);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"touch down 0.00 0.00 32"});
}

TEST_CASE("Fingers: an error releases what the plugin holds down") {
  const auto loaded = load(R"(
    task.spawn(function()
      dev.touch("down", 100, 200, 1)
      dev.touch("move", 300, 400, 1)
      dev.touch("down", 0, 0, 2)
      dev.touch("up", 0, 0, 2)
      dev.key("VOLUME_UP", "down")
      dev.key("BACK", "down")
      dev.key("BACK", "up")
      task.sleep(10)
      error("broken")
    end)
  )");
  loaded->tick();
  loaded->device.calls.clear();
  loaded->clock.advance(milliseconds(10));
  loaded->tick();
  CHECK(has(loaded->error(), "broken"));
  // Finger 1 goes up where it was last, and the key that is down goes up.
  CHECK(loaded->device.calls == Calls{"touch up 0.30 0.20 1", "key up 24"});
}

TEST_CASE("Fingers: stop releases what is held, after the close variables") {
  const auto loaded = load(R"(
    task.spawn(function()
      dev.touch("down", 0, 0, 0)
      dev.touch("down", 0, 0, 1)
      local guard <close> = setmetatable({}, {
        __close = function() dev.touch("up", 0, 0, 0) end })
      task.sleep(1000)
    end)
  )");
  loaded->tick();
  loaded->device.calls.clear();
  loaded->plugin->stop(loaded->device);
  // Finger 0 went up in the task, once. Finger 1 goes up from the record.
  CHECK(loaded->device.calls ==
        Calls{"touch up 0.00 0.00 0", "touch up 0.00 0.00 1"});
}

TEST_CASE("Fingers: the end of the mirror forgets what was held") {
  const auto loaded = load(R"(
    task.spawn(function()
      dev.touch("down", 0, 0, 0)
      dev.key("HOME", "down")
      task.sleep(1000)
    end)
  )");
  loaded->tick();
  loaded->tick(false);
  loaded->device.calls.clear();
  loaded->plugin->stop(loaded->device);
  CHECK(loaded->device.calls.empty());
}

TEST_CASE("Tasks: a press gives the task that still runs, until it ends") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "play", text = "Wait",
      onPressed = function() task.sleep(100) end })
    panel.add(ui.IconButton{ icon = "play", text = "Now",
      onPressed = function() end })
  )");
  const auto& column = std::get<GridLayout>(loaded->plugin->root().node);
  const auto pressOf = [&](const size_t i_index) {
    const auto& button = std::get<IconButton>(column.cells.at(i_index)->node);
    return loaded->plugin->call(std::get<FunctionRef>(button.press),
                                loaded->device,
                                {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  };
  const std::optional<uint64_t> waiting = pressOf(0U);
  REQUIRE(waiting.has_value());
  CHECK(loaded->plugin->runs(*waiting));
  CHECK_FALSE(pressOf(1U).has_value());  // it ended at once

  loaded->clock.advance(milliseconds(100));
  loaded->tick();
  CHECK_FALSE(loaded->plugin->runs(*waiting));
  CHECK(loaded->error().empty());
}

}  // namespace iv::plugin
