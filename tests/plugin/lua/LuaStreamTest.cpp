// The streams of adbDeviceChannel: spawn, openTunnel, and the readers.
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

TEST_CASE("Streams: adbDeviceChannel has spawn and openTunnel") {
  const auto loaded = load(R"(
    assert(type(adbDeviceChannel.spawn) == "function")
    assert(type(adbDeviceChannel.openTunnel) == "function")
    assert(adbDeviceChannel.connect == nil)
  )");
  CHECK(loaded->error().empty());
}

TEST_CASE("Streams: spawn waits for the process, then reads its lines") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p = adbDeviceChannel.spawn("getevent -l")
      adbDeviceChannel.shell("open")
      for line in p.stdout:lines() do adbDeviceChannel.shell("out " .. line) end
      adbDeviceChannel.shell("err " .. p.stderr:read())
      adbDeviceChannel.shell("code " .. p:wait())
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
      local s = adbDeviceChannel.openTunnel("tcp:8080")
      adbDeviceChannel.shell(s:read(3))
      adbDeviceChannel.shell(s:read())
      adbDeviceChannel.shell(tostring(s:read()))
    end)
  )");
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"tunnel tcp:8080"});
  FakeStream& stream = streamOf(*loaded);
  stream.open(false);
  stream.give(STREAM_CHANNEL_STDOUT, "hello");
  loaded->tick();
  stream.end();
  loaded->tick();
  CHECK(loaded->device.calls ==
        Calls{"tunnel tcp:8080", "shell hel", "shell lo", "shell nil"});
}

TEST_CASE("Streams: an error gives nil, the reason and the device's message") {
  const auto loaded = load(R"(
    task.spawn(function()
      local s, why, message = adbDeviceChannel.openTunnel("localabstract:x")
      adbDeviceChannel.shell(tostring(s) .. " " .. why .. " " .. message)
      local p = adbDeviceChannel.spawn("ls")
      local a, b = p.stdout:read()
      adbDeviceChannel.shell(tostring(a) .. " " .. b)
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
  CHECK(loaded->device.calls == Calls{"tunnel localabstract:x",
                                      "shell nil failed connection refused",
                                      "spawn ls", "shell nil no device"});
}

TEST_CASE("Streams: write waits for room, and stops at the end") {
  const auto loaded = load(R"(
    task.spawn(function()
      local p = adbDeviceChannel.spawn("cat")
      adbDeviceChannel.shell(tostring(p:write("a")))
      p:closeInput()
      p:close()
      local ok, why = p:write("b")
      adbDeviceChannel.shell(tostring(ok) .. " " .. why)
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
       {"adbDeviceChannel.openTunnel('tcp:0')",
        "adbDeviceChannel.openTunnel('tcp:70000')",
        "adbDeviceChannel.openTunnel('tcp:80x')",
        "adbDeviceChannel.openTunnel('localabstract:')",
        "adbDeviceChannel.openTunnel('udp:53')", "adbDeviceChannel.spawn('')",
        "adbDeviceChannel.spawn(3)"}) {
    const auto loaded =
        load(std::string("task.spawn(function() ") + call + " end)");
    loaded->tick();
    CHECK_FALSE(loaded->error().empty());
    CHECK(loaded->device.calls.empty());
  }
}

TEST_CASE("Streams: spawn waits only in a task") {
  const auto loaded = load(R"(
    local ok, why = pcall(adbDeviceChannel.spawn, "ls")
    assert(not ok and why:find("can wait only in a task"))
  )");
  CHECK(loaded->error().empty());
}

TEST_CASE("Streams: with no device, or too many streams, none opens") {
  // The error shows what spawn gave: with no device, a shell is dropped.
  const auto loaded = load(R"(
    task.spawn(function()
      local p, why = adbDeviceChannel.spawn("ls")
      error("got " .. tostring(p) .. " " .. why)
    end)
  )");
  loaded->device.adbReady = false;
  loaded->tick();
  CHECK(has(loaded->error(), "got nil no device"));
  CHECK(loaded->device.calls.empty());

  const auto full = load(R"(
    task.spawn(function()
      local p, why = adbDeviceChannel.spawn("ls")
      adbDeviceChannel.shell(tostring(p) .. " " .. why)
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
        local p <close> = adbDeviceChannel.spawn("one")
      end
      adbDeviceChannel.spawn("two")  -- dropped at once
      collectgarbage()
      kept = adbDeviceChannel.spawn("three")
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

  loaded->plugin->stop();
  CHECK(streamOf(*loaded, 2U).closed);
}

TEST_CASE("Streams: a cancelled task that waits on a stream lets it go") {
  const auto loaded = load(R"(
    local t = task.spawn(function()
      local p <close> = adbDeviceChannel.spawn("top")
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
      local p = adbDeviceChannel.spawn("ls")
      p.stdout:write("x")
    end)
  )");
  loaded->tick();
  streamOf(*loaded).open();
  loaded->tick();
  CHECK(has(loaded->error(), "write works on a process or a socket"));
}

}  // namespace iv::plugin
