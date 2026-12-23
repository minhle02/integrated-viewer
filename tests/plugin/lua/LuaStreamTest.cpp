// The streams of plugin API 2: dev.spawn, dev.connect, and the readers.
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>

#include "LuaTestSupport.h"

namespace iv::plugin {

using test::Calls;
using test::has;
using test::load;

namespace {

// The n-th stream that the plugin opened.
FakeStream& streamOf(test::Loaded& o_loaded, const size_t i_index = 0U) {
  REQUIRE(o_loaded.device.streams.size() > i_index);
  return *o_loaded.device.streams[i_index];
}

}  // namespace

TEST_CASE("Streams: API 1 has no spawn") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "play", text = "x",
      onPressed = function(dev) assert(dev.spawn == nil) end })
  )",
                           1U);
  CHECK(loaded->error().empty());
}

TEST_CASE("Streams: spawn waits for the process, then reads its lines") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p = dev.spawn("getevent -l")
      dev.shell("open")
      for line in p.stdout:lines() do dev.shell("out " .. line) end
      dev.shell("err " .. p.stderr:read())
      dev.shell("code " .. p:wait())
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"spawn getevent -l"});
  FakeStream& stream = streamOf(*loaded);
  loaded->tick();
  CHECK(loaded->device.calls.size() == 1U);  // still opening

  stream.open();
  loaded->tick();
  CHECK(loaded->device.calls.back() == "shell open");
  stream.give(STREAM_CHANNEL_STDOUT, "one\ntw");
  loaded->tick();
  CHECK(loaded->device.calls.back() == "shell out one");
  stream.give(STREAM_CHANNEL_STDOUT, "o\r\n");
  stream.give(STREAM_CHANNEL_STDERR, "bad");
  stream.exit(4);
  stream.end();
  loaded->tick();
  CHECK(loaded->error().empty());
  CHECK(loaded->device.calls == Calls{"spawn getevent -l", "shell open",
                                      "shell out one", "shell out two",
                                      "shell err bad", "shell code 4"});
}

TEST_CASE("Streams: read gives at most max, and nil at the end") {
  const auto loaded = load(R"(
    task.spawn(function()
      local s = dev.connect("tcp:8080")
      dev.shell(s:read(3))
      dev.shell(s:read())
      dev.shell(tostring(s:read()))
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"connect tcp:8080"});
  FakeStream& stream = streamOf(*loaded);
  stream.open(false);
  stream.give(STREAM_CHANNEL_STDOUT, "hello");
  loaded->tick();
  stream.end();
  loaded->tick();
  CHECK(loaded->device.calls ==
        Calls{"connect tcp:8080", "shell hel", "shell lo", "shell nil"});
}

TEST_CASE("Streams: an error gives nil, the reason and the device's message") {
  const auto loaded = load(R"(
    task.spawn(function()
      local s, why, message = dev.connect("localabstract:x")
      dev.shell(tostring(s) .. " " .. why .. " " .. message)
      local p = dev.spawn("ls")
      local a, b = p.stdout:read()
      dev.shell(tostring(a) .. " " .. b)
    end)
  )");
  loaded->tick();
  streamOf(*loaded).end(STREAM_ERROR_FAILED, "connection refused");
  loaded->tick();
  FakeStream& process = streamOf(*loaded, 1U);
  process.open();
  loaded->tick();
  process.end(STREAM_ERROR_NO_DEVICE);
  loaded->tick();
  CHECK(loaded->error().empty());
  CHECK(loaded->device.calls == Calls{"connect localabstract:x",
                                      "shell nil failed connection refused",
                                      "spawn ls", "shell nil no device"});
}

TEST_CASE("Streams: write waits for room, and stops at the end") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p = dev.spawn("cat")
      dev.shell(tostring(p:write("a")))
      p:closeInput()
      p:close()
      local ok, why = p:write("b")
      dev.shell(tostring(ok) .. " " .. why)
    end)
  )");
  loaded->tick();
  FakeStream& stream = streamOf(*loaded);
  stream.room = false;  // the write waits
  stream.open();
  loaded->ticks(2U);
  CHECK(stream.written.empty());
  CHECK(loaded->device.calls == Calls{"spawn cat"});

  stream.room = true;
  loaded->tick();
  CHECK(loaded->error().empty());
  CHECK(stream.written == "a");
  CHECK(stream.inputClosed);
  CHECK(stream.closed);
  CHECK(loaded->device.calls ==
        Calls{"spawn cat", "shell true", "shell nil closed"});
}

TEST_CASE("Streams: a bad address or command is an error") {
  for (const char* const call :
       {"dev.connect('tcp:0')", "dev.connect('tcp:70000')",
        "dev.connect('tcp:80x')", "dev.connect('localabstract:')",
        "dev.connect('udp:53')", "dev.spawn('')", "dev.spawn(3)"}) {
    const auto loaded =
        load(std::string("task.spawn(function() ") + call + " end)");
    loaded->tick();
    CHECK_FALSE(loaded->error().empty());
    CHECK(loaded->device.calls.empty());
  }
}

TEST_CASE("Streams: spawn waits only in a task") {
  const auto loaded = load(R"(
    local ok, why = pcall(dev.spawn, "ls")
    assert(not ok and why:find("can wait only in a task"))
  )");
  CHECK(loaded->error().empty());
}

TEST_CASE("Streams: with no mirror, or too many streams, none opens") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p, why = dev.spawn("ls")
      dev.shell(tostring(p) .. " " .. why)
    end)
  )");
  loaded->tick(false);
  CHECK(loaded->device.calls == Calls{"shell nil no device"});

  const auto full = load(R"(
    task.spawn(function()
      local p, why = dev.spawn("ls")
      dev.shell(tostring(p) .. " " .. why)
    end)
  )");
  full->device.full = true;
  full->tick();
  CHECK(full->device.calls == Calls{"spawn ls", "shell nil busy"});
}

TEST_CASE("Streams: a stream closes with <close>, collection and the stop") {
  const auto loaded = load(R"(
    task.spawn(function()
      do
        local p <close> = dev.spawn("one")
      end
      dev.spawn("two")  -- dropped at once
      collectgarbage()
      kept = dev.spawn("three")
    end)
  )");
  loaded->tick();
  streamOf(*loaded).open();
  loaded->tick();
  CHECK(streamOf(*loaded).closed);
  streamOf(*loaded, 1U).open();
  loaded->tick();
  REQUIRE(loaded->device.streams.size() == 3U);
  CHECK(streamOf(*loaded, 1U).closed);
  streamOf(*loaded, 2U).open();
  loaded->tick();
  CHECK_FALSE(streamOf(*loaded, 2U).closed);

  loaded->plugin->stop(loaded->device);
  CHECK(streamOf(*loaded, 2U).closed);
}

TEST_CASE("Streams: a cancelled task that waits on a stream lets it go") {
  const auto loaded = load(R"(
    local t = task.spawn(function()
      local p <close> = dev.spawn("top")
      p.stdout:read()
    end)
    task.spawn(function() task.sleep(10); t:cancel() end)
  )");
  loaded->tick();
  FakeStream& stream = streamOf(*loaded);
  stream.open();
  loaded->tick();
  CHECK_FALSE(stream.closed);
  loaded->clock.advance(test::milliseconds(10));
  loaded->tick();
  CHECK(loaded->error().empty());
  CHECK(stream.closed);
}

TEST_CASE("Streams: write works only on a process or a socket") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p = dev.spawn("ls")
      p.stdout:write("x")
    end)
  )");
  loaded->tick();
  streamOf(*loaded).open();
  loaded->tick();
  CHECK(has(loaded->error(), "write works on a process or a socket"));
}

}  // namespace iv::plugin
