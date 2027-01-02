// BrowserSharedMirror with a fake window.ivMirrorHost, and the fake browser of
// the video tests. All of it runs on the main thread, where the page's would.

#include <emscripten/emscripten.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../platform/web/OnMain.h"
#include "../shared/SampleInputs.h"
#include "iv/scrcpy/web/BrowserSharedMirror.h"

// In FakeVideo.js.
extern "C" {
void ivTestAddVideo();
void ivTestRemoveVideo();
int32_t ivTestVideoLog(char* o_target, int32_t i_size);
int32_t ivTestVideoStyle(char* o_target, int32_t i_size);
}

namespace iv::scrcpy {
namespace {

using std::chrono::milliseconds;

constexpr milliseconds SHORT{5};
constexpr milliseconds LONG{5000};
constexpr uint64_t TICKET = 7U;

// A host that keeps its calls in log, and the events of the last open.
constexpr const char* HOST = R"(
  globalThis.MediaStream = class { constructor(tracks) { this.tracks = tracks; } };
  globalThis.fake = {log: [], inputs: [], events: null, displays: async () => []};
  globalThis.ivMirrorHost = {
    title: 'Lab mirror',
    displays(serial, options) {
      fake.log.push('displays ' + serial);
      fake.signal = options.signal;
      return fake.displays();
    },
    open(request, events) {
      fake.log.push('open ' + request.serial + ' ' + request.displayId);
      fake.events = events;
      fake.onOpen?.(events);
      return {
        send: (input) => fake.inputs.push(JSON.stringify(input)),
        close: () => fake.log.push('close'),
      };
    },
  };
)";

// Runs a script on the main thread, and gives its value as a text.
std::string js(const std::string& i_script) {
  std::string out;
  platform::onMain([&] {
    const char* const text =
        emscripten_run_script_string(("String(" + i_script + ")").c_str());
    out = text == nullptr ? "" : text;
  });
  return out;
}

void run(const std::string& i_script) {
  platform::onMain([&] { emscripten_run_script(i_script.c_str()); });
}

std::string textOf(int32_t (*const i_read)(char*, int32_t)) {
  std::array<char, 1024U> text{};
  i_read(text.data(), static_cast<int32_t>(text.size()));
  return text.data();
}

// A page with the fake host, and one mirror of it.
class Page {
 public:
  explicit Page(const SharedMirrorTimes& i_times = {}) {
    ivTestAddVideo();
    run(HOST);
    platform::onMain([&] {
      m_video = std::make_unique<platform::BrowserVideo>();
      m_mirror = std::make_unique<BrowserSharedMirror>(
          *m_video, [this] { ++m_woken; }, i_times);
    });
  }
  Page(const Page&) = delete;
  Page& operator=(const Page&) = delete;
  ~Page() {
    forget();
    run("delete globalThis.ivMirrorHost; delete globalThis.fake;"
        "delete globalThis.MediaStream;");
    ivTestRemoveVideo();
  }

  // The mirror goes, and then its video.
  void forget() {
    platform::onMain([&] {
      m_mirror.reset();
      m_video.reset();
    });
  }

  void with(const std::function<void(BrowserSharedMirror&)>& i_work) {
    platform::onMain([&] { i_work(*m_mirror); });
  }
  void start(const uint64_t i_ticket = TICKET) {
    with([&](BrowserSharedMirror& o_mirror) {
      o_mirror.start({.serial = "R1", .displayId = 2U, .ticket = i_ticket});
    });
  }
  void place() {
    platform::onMain(
        [&] { m_video->place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F); });
  }

  // The events so far.
  std::vector<MirrorEvent> events() {
    std::vector<MirrorEvent> out;
    with([&](BrowserSharedMirror& o_mirror) { out = o_mirror.drain(); });
    return out;
  }
  // The next event of a kind. The others before it are dropped.
  template <class Event>
  std::optional<Event> next() {
    const auto deadline = std::chrono::steady_clock::now() + LONG;
    while (std::chrono::steady_clock::now() < deadline) {
      for (MirrorEvent& event : events()) {
        if (auto* const wanted = std::get_if<Event>(&event)) {
          return std::move(*wanted);
        }
      }
      std::this_thread::sleep_for(SHORT);
    }
    return std::nullopt;
  }
  uint32_t woken() const { return m_woken; }

 private:
  uint32_t m_woken = 0U;
  std::unique_ptr<platform::BrowserVideo> m_video;
  std::unique_ptr<BrowserSharedMirror> m_mirror;
};

std::optional<SharedMirrorOffer> offer() {
  std::optional<SharedMirrorOffer> out;
  platform::onMain([&] { out = BrowserSharedMirror::offer(); });
  return out;
}

constexpr const char* STARTED =
    "fake.events.started({deviceName: 'Tab', width: 800, height: 600})";

}  // namespace

TEST_CASE("BrowserSharedMirror: the page says what it offers") {
  CHECK_FALSE(offer().has_value());
  const Page page;
  REQUIRE(offer().has_value());
  CHECK(offer()->title == "Lab mirror");
  CHECK_FALSE(offer()->isDefault);

  run("ivMirrorHost.isDefault = true; delete ivMirrorHost.title");
  CHECK(offer()->title == "Shared mirror");
  CHECK(offer()->isDefault);

  run("delete ivMirrorHost.open");
  CHECK_FALSE(offer().has_value());
}

TEST_CASE("BrowserSharedMirror: a mirror starts, changes its size and ends") {
  Page page;
  page.start();
  CHECK(js("fake.log") == "open R1 2");
  const auto phase = page.next<PhaseChanged>();
  REQUIRE(phase.has_value());
  CHECK(phase->ticket == TICKET);
  CHECK(phase->step == MIRROR_STEP_JOINING);

  run(STARTED);
  run(STARTED);  // a second one means nothing
  std::vector<MirrorEvent> events = page.events();
  REQUIRE(events.size() == 1U);
  const auto& started = std::get<Started>(events[0]);
  CHECK(started.ticket == TICKET);
  CHECK(started.deviceName == "Tab");
  CHECK(started.width == 800U);
  CHECK(started.height == 600U);

  run("fake.events.sized({width: 600, height: 800})");
  const auto sized = page.next<VideoSized>();
  REQUIRE(sized.has_value());
  CHECK(sized->width == 600U);
  CHECK(sized->height == 800U);

  run("fake.events.link({transport: 'WebRTC', roundTripMs: 12})");
  run("fake.events.stopped('the device is gone')");
  const auto stopped = page.next<Stopped>();
  REQUIRE(stopped.has_value());
  CHECK(stopped->ticket == TICKET);
  REQUIRE(stopped->error.has_value());
  CHECK(stopped->error->message == "the device is gone");
  // The host ended it, so it is not told to. Nothing comes after the end.
  CHECK(js("fake.log") == "open R1 2");
  run(std::string(STARTED) + "; fake.events.stopped('again')");
  CHECK(page.events().empty());
  CHECK(page.woken() > 0U);
}

TEST_CASE("BrowserSharedMirror: a stop closes the mirror and tells nothing") {
  Page page;
  page.start();
  run(STARTED);
  page.events();
  page.with([](BrowserSharedMirror& o_mirror) {
    o_mirror.stop();
    o_mirror.stop();
    o_mirror.send(BackOrScreenOn{});
  });
  run("fake.events.stopped('late')");
  CHECK(js("fake.log") == "open R1 2,close");
  CHECK(js("fake.inputs.length") == "0");
  CHECK(page.events().empty());
}

TEST_CASE("BrowserSharedMirror: a new start drops the news of the old one") {
  Page page;
  page.start(1U);
  run("fake.old = fake.events");
  page.start(2U);
  CHECK(js("fake.log") == "open R1 2,close,open R1 2");
  page.events();
  run("fake.old.started({deviceName: 'Old', width: 1, height: 1});"
      "fake.old.stopped('old')");
  CHECK(page.events().empty());
  run(STARTED);
  const auto started = page.next<Started>();
  REQUIRE(started.has_value());
  CHECK(started->ticket == 2U);
}

TEST_CASE("BrowserSharedMirror: a host that fails ends the mirror") {
  Page page({.start = milliseconds{50}, .list = milliseconds{50}});
  std::string wanted;
  SECTION("open throws") {
    run("ivMirrorHost.open = () => { throw new Error('no backend'); }");
    wanted = "no backend";
  }
  SECTION("open gives nothing") {
    run("ivMirrorHost.open = () => {}");
    wanted = "window.ivMirrorHost.open gave no mirror.";
  }
  SECTION("it stops before open returns") {
    run("fake.onOpen = (events) => events.stopped('no such display')");
    wanted = "no such display";
  }
  SECTION("it never starts") {
    wanted = "The shared mirror did not start in 0.05 s.";
  }
  SECTION("it gives no size") {
    run("fake.onOpen = (events) => events.started({deviceName: 'Tab'})");
    wanted = "The shared mirror gave no video size.";
  }
  page.start();
  const auto stopped = page.next<Stopped>();
  REQUIRE(stopped.has_value());
  REQUIRE(stopped->error.has_value());
  CHECK(stopped->error->message == wanted);
}

TEST_CASE("BrowserSharedMirror: a started mirror has no time limit") {
  Page page({.start = milliseconds{30}, .list = milliseconds{30}});
  page.start();
  run(STARTED);
  page.events();
  std::this_thread::sleep_for(milliseconds{100});
  CHECK(page.events().empty());
}

TEST_CASE("BrowserSharedMirror: each input is as the samples have it") {
  Page page;
  page.start();
  page.with([](BrowserSharedMirror& o_mirror) {
    for (const ControlMessage& message : SampleInputs::all()) {
      o_mirror.send(message);
    }
  });
  std::ifstream file(IV_SAMPLE_INPUTS);
  std::vector<std::string> lines;
  for (std::string line; std::getline(file, line);) {
    lines.push_back(line);
  }
  REQUIRE(lines.size() == SampleInputs::all().size());
  REQUIRE(js("fake.inputs.length") == std::to_string(lines.size()));
  for (size_t index = 0U; index < lines.size(); ++index) {
    CHECK(js("fake.inputs[" + std::to_string(index) + "]") == lines[index]);
  }
}

TEST_CASE(
    "BrowserSharedMirror: an input that the host throws on ends nothing") {
  Page page;
  page.start();
  run(STARTED);
  page.events();
  run("fake.onOpen = null; globalThis.quiet = console.error;"
      "console.error = () => {}; fake.inputs.push = () => { throw 1; }");
  page.with([](BrowserSharedMirror& o_mirror) { o_mirror.send(Touch{}); });
  run("console.error = quiet");
  CHECK(page.events().empty());
}

TEST_CASE("BrowserSharedMirror: a media track shows in a video element") {
  Page page;
  page.place();
  // The canvas, as the built-in mirror has it.
  CHECK(textOf(ivTestVideoStyle).starts_with("iv-video-1 block"));
  page.start();
  run("fake.events.track('the track')");
  // At the place that the canvas had. ivTestVideoStyle tells of the last one
  // made.
  CHECK(textOf(ivTestVideoStyle)
            .starts_with("iv-video-live-1 block fixed none 210px 120px 400px "
                         "200px"));
  page.place();
  CHECK(textOf(ivTestVideoStyle).starts_with("iv-video-live-1 block"));

  page.with([](BrowserSharedMirror& o_mirror) { o_mirror.stop(); });
  CHECK(textOf(ivTestVideoStyle).starts_with("iv-video-live-1 none"));
}

TEST_CASE("BrowserSharedMirror: packets go to the decoder") {
  Page page;
  page.start();
  run(STARTED);
  page.events();

  SECTION("with the codec of the SPS") {
    // The SPS of an x264 stream, as SpsReaderTest has it.
    run("fake.events.packet({isKeyFrame: true, pts: 5, bytes: new Uint8Array("
        "[0,0,0,1,0x67,0x64,0,0x28,0xac,0xd9,0x40,0x78,2,0x27,0xe5,0xc0,0x44,"
        "0,0,3,0,4,0,0,3,0,0xf0,0x3c,0x60,0xc6,0x58])})");
    run("fake.events.packet({isKeyFrame: false, pts: 6, "
        "bytes: new Uint8Array([1, 2, 3])})");
    CHECK(textOf(ivTestVideoLog) ==
          "new|configure avc1.640028|decode key 5 31|decode delta 6 3");
    CHECK(page.events().empty());
  }
  SECTION("a first key frame with no SPS ends the mirror") {
    run("fake.events.packet({isKeyFrame: true, pts: 5, "
        "bytes: new Uint8Array([0, 0, 0, 1, 0x65])})");
    const auto stopped = page.next<Stopped>();
    REQUIRE(stopped.has_value());
    CHECK(stopped->error->message ==
          "The first key frame of the shared mirror has no SPS.");
    CHECK(js("fake.log") == "open R1 2,close");
  }
  SECTION("a packet with no bytes ends the mirror") {
    run("fake.events.packet({isKeyFrame: true, pts: 5, bytes: [1]})");
    CHECK(page.next<Stopped>().has_value());
  }
}

TEST_CASE("BrowserSharedMirror: the displays, with the built-in one first") {
  Page page;
  run("fake.displays = async () => [{id: 4, width: 1280, height: 720}, {id: "
      "-1},"
      "{id: 0, width: 800, height: 600, device: 'Built-in Screen'}]");
  page.with(
      [](BrowserSharedMirror& o_mirror) { o_mirror.listDisplays("R1", 3U); });
  const auto listed = page.next<DisplaysListed>();
  REQUIRE(listed.has_value());
  CHECK(listed->ticket == 3U);
  CHECK_FALSE(listed->error.has_value());
  CHECK(listed->displays ==
        std::vector<Display>{{0U, 800U, 600U, std::string("Built-in Screen")},
                             {4U, 1280U, 720U, std::nullopt}});
}

TEST_CASE("BrowserSharedMirror: displays that do not come") {
  Page page({.start = milliseconds{50}, .list = milliseconds{50}});
  std::string wanted;
  SECTION("the host rejects") {
    run("fake.displays = async () => { throw new Error('no such device'); }");
    wanted = "no such device";
  }
  SECTION("the host throws") {
    run("fake.displays = () => { throw new Error('broken'); }");
    wanted = "broken";
  }
  SECTION("the host never answers") {
    run("fake.displays = () => new Promise(() => {})");
    wanted = "The displays did not come in 0.05 s.";
  }
  page.with(
      [](BrowserSharedMirror& o_mirror) { o_mirror.listDisplays("R1", 3U); });
  const auto listed = page.next<DisplaysListed>();
  REQUIRE(listed.has_value());
  REQUIRE(listed->error.has_value());
  CHECK(listed->error->message == wanted);
  CHECK(js("fake.signal.aborted") == "true");
}

TEST_CASE("BrowserSharedMirror: its end closes the mirror") {
  Page page;
  page.start();
  page.forget();
  CHECK(js("fake.log") == "open R1 2,close");
}

}  // namespace iv::scrcpy
