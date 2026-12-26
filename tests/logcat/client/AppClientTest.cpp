#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "FakePort.h"
#include "iv/host/Frame.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/client/AppClient.h"
#include "iv/logcat/wire/StreamWire.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/ui/UserPalette.h"
#include "kvstorage/MemoryKvBackend.h"

namespace iv::logcat {
namespace {

static_assert(static_cast<uint8_t>(FRAME_KIND_ENGINE_MESSAGE) ==
              static_cast<uint8_t>(host::FRAME_KIND_ENGINE_MESSAGE));
static_assert(static_cast<uint8_t>(FRAME_KIND_STREAM_MESSAGE) ==
              static_cast<uint8_t>(host::FRAME_KIND_STREAM_MESSAGE));
static_assert(static_cast<uint8_t>(FRAME_KIND_MAX) ==
              static_cast<uint8_t>(host::FRAME_KIND_MAX));

constexpr viewfb::PanelId LOG = viewfb::PanelId::Log;

// The client, with a port that stands for the UI and the program.
struct Rig {
  explicit Rig(const bool i_streams = false)
      : client(port, {.streams = i_streams}) {
    client.pump();
  }

  void send(const std::vector<std::byte>& i_intent) { client.intent(i_intent); }

  // The requests the client has sent to the engine since the last call.
  std::vector<Request> requests() {
    std::vector<Request> requests;
    for (; m_read < port.sent.size(); ++m_read) {
      const SentMessage& message = port.sent[m_read];
      if (message.kind == FRAME_KIND_ENGINE_MESSAGE) {
        requests.push_back(Wire::decodeRequest(message.bytes).value());
      }
    }
    return requests;
  }

  // What the engine says.
  void engine(const std::vector<Event>& i_events) {
    client.received(FRAME_KIND_ENGINE_MESSAGE, Wire::encode(i_events));
    client.pump();
  }

  FakePort port;
  AppClient client;

 private:
  size_t m_read = 0U;
};

Row rowOf(const uint64_t i_number) {
  Row row;
  row.id = {0U, i_number};
  row.lineNumber = i_number;
  row.line = "09:00 12 34 W Gps: lost fix " + std::to_string(i_number);
  row.clockTime = {0U, 5U};
  row.pid = {6U, 2U};
  row.tid = {9U, 2U};
  row.levelText = {12U, 1U};
  row.tag = {14U, 3U};
  row.message = {19U, static_cast<uint32_t>(row.line.size()) - 19U};
  row.level = LOG_LEVEL_WARNING;
  return row;
}

// How many rows a panel has, and under which view of its layers.
struct Counted {
  uint64_t rows = 0U;
  uint64_t view = 0U;
};

// Answers the last fetch of rows among these requests.
void answer(Rig& i_rig, const std::vector<Request>& i_requests,
            const Counted i_counted) {
  const FetchRows* fetch = nullptr;
  for (const Request& request : i_requests) {
    if (const auto* const one = std::get_if<FetchRows>(&request)) {
      fetch = one;
    }
  }
  REQUIRE(fetch != nullptr);
  const uint64_t first = std::get<uint64_t>(fetch->start);
  RowsReady ready;
  ready.run = 1U;
  ready.view = i_counted.view;
  ready.panel = fetch->panel;
  ready.firstRow = first;
  ready.rowCount = i_counted.rows;
  ready.ticket = fetch->ticket;
  for (uint64_t row = first;
       row < std::min(i_counted.rows, first + fetch->count); ++row) {
    ready.rows.push_back(rowOf(row));
  }
  i_rig.engine({ready});
}

// A file of a hundred lines open, the log ten rows tall, and its rows here.
void openLog(Rig& i_rig) {
  i_rig.send(Intents::openPaths({"/logs/a.log"}));
  i_rig.send(Intents::resized(LOG, 10.0));
  i_rig.requests();
  i_rig.engine({PanelProgress{1U, PANEL_LOG, 0U, 100U, 100U, 100U}});
  answer(i_rig, i_rig.requests(), {.rows = 100U});
  i_rig.requests();  // for the rows around those in view
}

std::string textOf(const viewfb::Cell* const i_cell) {
  return std::string(i_cell->text()->begin(), i_cell->text()->end());
}

TEST_CASE("Every section is sent once, and then only when it changes") {
  Rig rig;
  REQUIRE(rig.port.states == SECTION_KIND_MAX);
  REQUIRE(rig.port.files()->phase() == viewfb::FilesPhaseKind::Closed);
  REQUIRE(rig.port.log()->emptiness() == viewfb::Emptiness::NothingOpen);
  REQUIRE(rig.port.search()->phase() == viewfb::SearchPhaseKind::Idle);
  REQUIRE_FALSE(rig.port.stream()->offered());
  REQUIRE(rig.port.bookmarks()->most() == 20U);
  rig.client.pump();
  REQUIRE(rig.port.states == SECTION_KIND_MAX);
}

TEST_CASE("Paths are opened in the order of their names") {
  Rig rig;
  rig.send(Intents::openPaths({"/logs/b.log", "/logs/a.log"}));
  const auto requests = rig.requests();
  REQUIRE(requests.size() == 1U);
  const auto& open = std::get<OpenFiles>(requests[0]);
  REQUIRE(open.files.size() == 2U);
  REQUIRE(open.files[0].path == "/logs/a.log");
  REQUIRE(open.files[0].volume == ports::VOLUME_ID_FILES);
  REQUIRE(rig.port.files()->phase() == viewfb::FilesPhaseKind::Loading);
  REQUIRE(rig.port.files()->open()->Get(1)->str() == "/logs/b.log");
  // The filters did not change, and were not sent again.
  REQUIRE(rig.port.countOf(viewfb::Section::FiltersSection) == 1U);
}

TEST_CASE("Paths to put in order first are not opened until told") {
  Rig rig;
  rig.send(Intents::openPaths({"/a.log", "/b.log"}, true));
  REQUIRE(rig.requests().empty());
  REQUIRE(rig.port.files()->arranging());
  rig.send(Intents::of([](auto& o_builder) {
    return viewfb::CreateFilesMove(o_builder, 1U, true);
  }));
  REQUIRE(rig.port.files()->ordering()->Get(0)->str() == "/b.log");
  rig.send(Intents::bare<viewfb::FilesOpen>());
  REQUIRE(std::get<OpenFiles>(rig.requests().at(0)).files[0].path == "/b.log");
  REQUIRE_FALSE(rig.port.files()->arranging());
}

TEST_CASE("Browsing asks the port for files and puts them in order") {
  Rig rig;
  rig.send(Intents::bare<viewfb::FilesBrowse>());
  REQUIRE(rig.port.filesWanted);
  rig.port.pumpAsked = false;
  rig.port.filesWanted({"/logs/a.log"});
  REQUIRE(rig.port.pumpAsked);  // the answer came later
  rig.client.pump();
  REQUIRE(rig.port.files()->arranging());
}

TEST_CASE("The rows in view are fetched and sent with their styles") {
  Rig rig;
  openLog(rig);
  const viewfb::RowsView* const rows = rig.port.log()->rows();
  REQUIRE(rows->row_count() == 100U);
  REQUIRE(rows->rows()->size() >= 10U);
  const viewfb::Row* const first = rows->rows()->Get(0);
  REQUIRE(first->line() == 1U);
  REQUIRE(textOf(first->time()) == "09:00");
  REQUIRE(textOf(first->tag()) == "Gps");
  REQUIRE(textOf(first->message()) == "lost fix 0");
  REQUIRE(first->mark() == 2U);  // yellow, for a warning
  REQUIRE(rows->thumb() != nullptr);
  REQUIRE(rows->menu() == nullptr);
  REQUIRE(rig.port.log()->emptiness() == viewfb::Emptiness::None);
}

TEST_CASE("A scroll gives the new state at once, and asks for more rows") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::scrolled(LOG, 50.0));
  // In the same call: the rows are not here yet, but the view has moved.
  REQUIRE(rig.port.log()->rows()->top_row() == 50U);
  const auto requests = rig.requests();
  REQUIRE_FALSE(requests.empty());
  answer(rig, requests, {.rows = 100U});
  REQUIRE(rig.port.log()->rows()->first_held() <= 50U);
}

TEST_CASE("A click selects a line, which is shown whole and can be copied") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::pressed(LOG, 2U));
  REQUIRE(rig.port.log()->rows()->selection()->first() == 2U);
  REQUIRE(rig.port.log()->detail()->line() == 3U);
  REQUIRE(rig.port.log()->detail()->file()->str() == "/logs/a.log");
  rig.send(Intents::pressed(LOG, 3U, true));
  REQUIRE(rig.port.log()->rows()->menu()->copy_count() == 2U);
  REQUIRE_FALSE(rig.port.log()->rows()->menu()->bookmark());
  rig.send(Intents::copy(LOG));
  REQUIRE(rig.port.clipboard.find("lost fix 2") != std::string::npos);
  REQUIRE(rig.port.clipboard.find("lost fix 3") != std::string::npos);
  REQUIRE(rig.port.notices()->copy() == viewfb::CopyNotice::Done);
  REQUIRE(rig.port.notices()->copied_lines() == 2U);

  // A field of each, and a filter of it.
  rig.send(Intents::copy(LOG, viewfb::CopyField::File));
  REQUIRE(rig.port.clipboard == "a.log\na.log");
  REQUIRE(rig.port.notices()->copy_field() == viewfb::CopyField::File);
  REQUIRE_FALSE(rig.port.notices()->copy_filter());
  REQUIRE(rig.port.notices()->copy_values() == 2U);
  rig.send(Intents::copy(LOG, viewfb::CopyField::File, true));
  REQUIRE(rig.port.clipboard == "(a\\.log)");
  REQUIRE(rig.port.notices()->copy_filter());
  REQUIRE(rig.port.notices()->copy_values() == 1U);
}

TEST_CASE("Ctrl-click selects lines apart, which the state lists as runs") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::pressed(LOG, 1U));
  rig.send(Intents::pressed(LOG, 4U, false, true));
  rig.send(Intents::pressed(LOG, 5U, true, true));
  const auto* const selection = rig.port.log()->rows()->selection();
  REQUIRE(selection->runs()->size() == 2U);
  REQUIRE(selection->runs()->Get(0)->first() == 1U);
  REQUIRE(selection->runs()->Get(0)->count() == 1U);
  REQUIRE(selection->runs()->Get(1)->first() == 4U);
  REQUIRE(selection->runs()->Get(1)->count() == 2U);
  REQUIRE(rig.port.log()->rows()->menu()->copy_count() == 3U);
  REQUIRE_FALSE(rig.port.log()->rows()->menu()->bookmark());
  rig.send(Intents::copy(LOG));
  REQUIRE(rig.port.notices()->copied_lines() == 3U);
  REQUIRE(rig.port.clipboard.find("lost fix 2") == std::string::npos);
  REQUIRE(rig.port.clipboard.find("lost fix 4") != std::string::npos);
}

TEST_CASE("The menu offers a bookmark, which is then listed") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::menuAt(LOG, 4U));
  REQUIRE(rig.port.log()->rows()->menu()->bookmark() ==
          viewfb::BookmarkChoice::Add);
  rig.send(Intents::bookmark(LOG, 4U));
  REQUIRE(rig.port.bookmarks()->items()->size() == 1U);
  REQUIRE(rig.port.bookmarks()->items()->Get(0)->number() == 5U);
  REQUIRE(rig.port.log()->rows()->menu()->bookmark() ==
          viewfb::BookmarkChoice::Already);
  rig.send(Intents::bookmark(LOG, 4U));
  REQUIRE(rig.port.bookmarks()->items()->size() == 1U);
}

TEST_CASE("A quick filter is sent to the engine, and highlighted once taken") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::quickMessage("fix"));
  REQUIRE(rig.port.filters()->quick_set());
  rig.send(Intents::bare<viewfb::QuickApply>());
  const auto requests = rig.requests();
  const auto layer = std::ranges::find_if(requests, [](const Request& i_one) {
    return std::holds_alternative<SetLayer>(i_one);
  });
  REQUIRE(layer != requests.end());
  REQUIRE(std::get<SetLayer>(*layer).layer == LAYER_QUICK);
  // The rows are read again, as the engine took the layer.
  rig.engine({PanelProgress{1U, PANEL_LOG, 1U, 100U, 100U, 100U}});
  std::vector<Request> all = rig.requests();
  all.insert(all.end(), requests.begin(), requests.end());
  RowsReady ready;
  ready.run = 1U;
  ready.view = 1U;
  ready.rowCount = 100U;
  ready.anchorRow = 0U;
  for (const Request& request : all) {
    if (const auto* const fetch = std::get_if<FetchRows>(&request)) {
      ready.ticket = std::max(ready.ticket, fetch->ticket);
    }
  }
  for (uint64_t row = 0U; row < 20U; ++row) {
    ready.rows.push_back(rowOf(row));
  }
  rig.engine({ready});
  const viewfb::Cell* const message =
      rig.port.log()->rows()->rows()->Get(0)->message();
  REQUIRE(message->spans()->size() == 1U);
  REQUIRE(message->spans()->Get(0)->offset() == 5U);
  REQUIRE(message->spans()->Get(0)->length() == 3U);
}

TEST_CASE("A search is sent when entered, and a click on a result opens it") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::searchEdit("fix"));
  REQUIRE(rig.requests().empty());
  REQUIRE(rig.port.search()->pattern()->str() == "fix");
  rig.send(Intents::bare<viewfb::Search>());
  rig.send(Intents::resized(viewfb::PanelId::Search, 5.0));
  REQUIRE(std::get<SetLayer>(rig.requests().at(0)).layer == LAYER_SEARCH);
  rig.engine({PanelProgress{1U, PANEL_SEARCH, 1U, 3U, 100U, 100U}});
  answer(rig, rig.requests(), {.rows = 3U, .view = 1U});
  REQUIRE(rig.port.search()->rows()->row_count() == 3U);
  REQUIRE(
      rig.port.search()->rows()->rows()->Get(0)->message()->spans()->size() ==
      1U);
  rig.send(Intents::pressed(viewfb::PanelId::Search, 1U));
  const auto requests = rig.requests();
  REQUIRE(std::ranges::any_of(requests, [](const Request& i_one) {
    const auto* const fetch = std::get_if<FetchRows>(&i_one);
    return fetch != nullptr && fetch->panel == PANEL_LOG &&
           std::holds_alternative<LineId>(fetch->start);
  }));
  REQUIRE(rig.port.log()->rows()->seeking());
}

TEST_CASE("Intents that cannot be taken change nothing") {
  Rig rig;
  const uint32_t before = rig.port.states;
  const std::vector<std::byte> garbage(16U, std::byte{0x5a});
  rig.send(garbage);
  rig.send({});
  rig.send(Intents::addTagFilter(viewfb::FilterKind::Positive, ""));
  rig.send(Intents::level(0U));
  rig.send(Intents::level(99U));
  rig.send(Intents::scrolled(static_cast<viewfb::PanelId>(7), 1.0));
  rig.send(Intents::scrolled(LOG, std::numeric_limits<double>::quiet_NaN()));
  REQUIRE(rig.port.states == before);
  REQUIRE(rig.requests().empty());
}

TEST_CASE("A color filter is given a color, and needs no reading") {
  Rig rig;
  rig.send(Intents::addTagFilter(viewfb::FilterKind::Color, "Gps"));
  REQUIRE(rig.port.filters()->items()->size() == 1U);
  const viewfb::UserColor* const color =
      rig.port.filters()->items()->Get(0)->user_color();
  REQUIRE(color != nullptr);
  REQUIRE(color->hue() == ui::USER_HUE_CYAN);
  REQUIRE(color->shade() == ui::USER_SHADE_TRUE);
  REQUIRE_FALSE(rig.port.filters()->can_apply());
  rig.send(Intents::addTagFilter(viewfb::FilterKind::Positive, "Gps"));
  REQUIRE(rig.port.filters()->can_apply());
}

TEST_CASE("The user colors are sent once, from the palette") {
  Rig rig;
  const viewfb::UserColorsSection* const colors = rig.port.userColors();
  REQUIRE(colors != nullptr);
  REQUIRE(colors->hues()->size() == ui::USER_HUE_MAX);
  REQUIRE(colors->hues()->Get(ui::USER_HUE_BLUE)->str() == "Blue");
  REQUIRE(colors->shades()->size() == ui::USER_SHADE_MAX);
  REQUIRE(colors->shades()->Get(ui::USER_SHADE_LIGHTER)->str() == "lighter");
  REQUIRE(colors->true_shade() == ui::USER_SHADE_TRUE);
  REQUIRE(colors->swatches()->size() == ui::USER_COLOR_COUNT);
  for (uint8_t shade = 0U; shade < ui::USER_SHADE_MAX; ++shade) {
    for (uint8_t hue = 0U; hue < ui::USER_HUE_MAX; ++hue) {
      const ui::UserColor color{static_cast<ui::UserHue>(hue),
                                static_cast<ui::UserShade>(shade)};
      const viewfb::UserSwatch* const swatch = colors->swatches()->Get(
          uint32_t{shade} * ui::USER_HUE_MAX + uint32_t{hue});
      REQUIRE(swatch->rgb() == ui::UserPalette::rgb(color));
      REQUIRE(swatch->ink() == ui::UserPalette::ink(color));
    }
  }
  openLog(rig);
  rig.send(Intents::addTagFilter(viewfb::FilterKind::Color, "Gps"));
  REQUIRE(rig.port.countOf(viewfb::Section::UserColorsSection) == 1U);
}

TEST_CASE("A filter's look goes to the filter list and to its rows") {
  Rig rig;
  openLog(rig);
  const viewfb::UserColor color(ui::USER_HUE_BLUE, ui::USER_SHADE_LIGHTER);
  rig.send(Intents::addMessageFilter(viewfb::FilterKind::Color, "lost", color,
                                     viewfb::UserColorStyle::Highlight));
  rig.send(Intents::bare<viewfb::FiltersApply>());
  const viewfb::FilterSpec* const spec = rig.port.filters()->items()->Get(0);
  REQUIRE(spec->user_color() != nullptr);
  REQUIRE(spec->user_color()->hue() == ui::USER_HUE_BLUE);
  REQUIRE(spec->user_color()->shade() == ui::USER_SHADE_LIGHTER);
  REQUIRE(spec->style() == viewfb::UserColorStyle::Highlight);
  REQUIRE(rig.port.log()->rows()->rows()->size() >= 1U);
  const viewfb::Row* const row = rig.port.log()->rows()->rows()->Get(0);
  REQUIRE(row->user_color() != nullptr);
  REQUIRE(row->user_color()->hue() == ui::USER_HUE_BLUE);
  REQUIRE(row->user_color()->shade() == ui::USER_SHADE_LIGHTER);
  REQUIRE(row->style() == viewfb::UserColorStyle::Highlight);
  // The level's mark gives way to the look.
  REQUIRE_FALSE(row->mark());
}

TEST_CASE("A filter with a color or a style out of range is refused") {
  Rig rig;
  const uint32_t before = rig.port.states;
  rig.send(Intents::addMessageFilter(
      viewfb::FilterKind::Color, "lost",
      viewfb::UserColor(ui::USER_HUE_MAX, ui::USER_SHADE_TRUE),
      viewfb::UserColorStyle::Text));
  rig.send(Intents::addMessageFilter(
      viewfb::FilterKind::Color, "lost",
      viewfb::UserColor(ui::USER_HUE_RED, ui::USER_SHADE_MAX),
      viewfb::UserColorStyle::Text));
  rig.send(Intents::addMessageFilter(
      viewfb::FilterKind::Color, "lost",
      viewfb::UserColor(ui::USER_HUE_RED, ui::USER_SHADE_TRUE),
      static_cast<viewfb::UserColorStyle>(2)));
  REQUIRE(rig.port.states == before);
}

TEST_CASE("Stream intents do nothing where the program does not stream") {
  Rig rig;
  rig.send(Intents::bare<viewfb::DevicesRetry>());
  rig.send(Intents::bare<viewfb::StreamStart>());
  REQUIRE(rig.port.sent.empty());
}

TEST_CASE("A stream is started, shown, and saved by copying its capture") {
  Rig rig(true);
  REQUIRE(rig.port.stream()->offered());
  const auto told = [&rig](const StreamEvent& i_event) {
    rig.client.received(FRAME_KIND_STREAM_MESSAGE, StreamWire::encode(i_event));
    rig.client.pump();
  };
  told(DeviceList{{{"abc", ports::DEVICE_STATUS_READY}}, {}});
  REQUIRE(rig.port.stream()->devices()->size() == 1U);
  REQUIRE(rig.port.stream()->can_start());
  rig.send(Intents::bare<viewfb::StreamStart>());
  const SentMessage start = rig.port.sent.back();
  REQUIRE(start.kind == FRAME_KIND_STREAM_MESSAGE);
  const auto request =
      std::get<StreamRequest>(StreamWire::decode(start.bytes).value());
  const uint64_t ticket = std::get<StartStream>(request).ticket;
  told(StreamChanged{ticket,
                     STREAM_STATUS_RUNNING,
                     std::nullopt,
                     {ports::VOLUME_ID_CAPTURES, "/captures/abc.log"},
                     JOIN_STATE_NONE});
  REQUIRE(rig.port.stream()->active());
  REQUIRE(rig.port.stream()->can_save());

  rig.send(Intents::bare<viewfb::StreamSave>());
  REQUIRE_FALSE(rig.port.suggestedName.empty());
  rig.port.nameWanted("/home/me/saved.log");
  rig.client.pump();
  REQUIRE(rig.port.copySource == "/captures/abc.log");
  REQUIRE(rig.port.copyDestination == "/home/me/saved.log");
  REQUIRE(rig.port.notices()->save() == viewfb::SaveNotice::Writing);
  rig.port.copyWanted(1234U);
  rig.client.pump();
  REQUIRE(rig.port.notices()->save() == viewfb::SaveNotice::Saved);
  REQUIRE(rig.port.notices()->saved_bytes() == 1234U);
}

TEST_CASE("A lost program is told in the state, and intents still answer") {
  Rig rig(true);
  openLog(rig);
  rig.client.closed("it ended");
  rig.client.pump();
  REQUIRE(rig.port.files()->phase() == viewfb::FilesPhaseKind::Failed);
  REQUIRE(rig.port.files()->failure()->str().find("it ended") !=
          std::string::npos);
  REQUIRE(rig.port.stream()->devices_error() != nullptr);
  rig.send(Intents::scrolled(LOG, 1.0));
}

TEST_CASE("An intent sent while a section is taken is carried out after") {
  Rig rig;
  bool once = true;
  rig.port.onState = [&](const viewfb::Section i_type) {
    if (once && i_type == viewfb::Section::FilesSection) {
      once = false;
      rig.send(Intents::level(LOG_LEVEL_ERROR));
    }
  };
  rig.send(Intents::openPaths({"/a.log"}));
  REQUIRE(rig.port.filters()->quick()->levels() == (1U << LOG_LEVEL_ERROR));
}

// A client whose settings hold recent values.
struct SettingsRig {
  SettingsRig() { client.pump(); }

  // Fills the backend before the store reads it.
  static kvstorage::Store openWithRecent(
      kvstorage::MemoryKvBackend& o_backend) {
    o_backend.texts["logcat.recent"] =
        "tag = ['WindowManager', 'ActivityManager', 'chatty']\n"
        "search = ['ANR in', 'timeout']\n";
    return kvstorage::Store::open(o_backend);
  }

  void send(const std::vector<std::byte>& i_intent) { client.intent(i_intent); }

  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = openWithRecent(backend);
  FakePort port;
  AppClient client{port, ClientSettings{.streams = false, .store = &store}};
};

TEST_CASE("The recent values of each field are matched for its text") {
  SettingsRig rig;
  const auto* const filters = rig.port.filters();
  REQUIRE(filters->suggestions()->size() == 4U);
  // An empty field: all values, newest first, with no marks.
  const auto* const tags = filters->suggestions()->Get(2)->items();
  REQUIRE(tags->size() == 3U);
  CHECK(tags->Get(0)->text()->str() == "WindowManager");
  const bool unmarked =
      tags->Get(0)->marks() == nullptr || tags->Get(0)->marks()->size() == 0U;
  CHECK(unmarked);
  CHECK(filters->suggestions()->Get(0)->items()->size() == 0U);

  rig.send(Intents::quickTag("actmgr"));
  const auto* const matched =
      rig.port.filters()->suggestions()->Get(2)->items();
  REQUIRE(matched->size() == 1U);
  CHECK(matched->Get(0)->text()->str() == "ActivityManager");
  CHECK(matched->Get(0)->distance() == 0U);
  REQUIRE(matched->Get(0)->marks()->size() == 6U);
  CHECK(matched->Get(0)->marks()->Get(0) == 0U);
  CHECK(matched->Get(0)->marks()->Get(5) == 14U);

  const auto* const search = rig.port.search()->suggestions();
  REQUIRE(search->size() == 2U);
  CHECK(search->Get(0)->text()->str() == "ANR in");
  rig.send(Intents::searchEdit("time"));
  REQUIRE(rig.port.search()->suggestions()->size() == 1U);
  CHECK(rig.port.search()->suggestions()->Get(0)->text()->str() == "timeout");
}

TEST_CASE("QuickCommit applies the quick filter, and a bad field is dropped") {
  Rig rig;
  openLog(rig);
  rig.send(Intents::quickMessage("fix"));
  rig.requests();
  rig.send(Intents::quickCommit(3U));
  const auto requests = rig.requests();
  const auto layer = std::ranges::find_if(requests, [](const Request& i_one) {
    return std::holds_alternative<SetLayer>(i_one);
  });
  REQUIRE(layer != requests.end());
  CHECK(std::get<SetLayer>(*layer).layer == LAYER_QUICK);
  rig.send(Intents::quickCommit(9U));
  CHECK(rig.requests().empty());
}

}  // namespace
}  // namespace iv::logcat
