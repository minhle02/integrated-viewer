#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "WindowLogPainter.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {
namespace {

const std::filesystem::path EXAMPLES =
    std::filesystem::path(IV_SOURCE_DIR) / "sdk/lua/examples";

logcat::Row rowOf(const std::string& i_message) {
  logcat::Row row;
  row.line = i_message;
  row.message = {0U, static_cast<uint32_t>(i_message.size())};
  return row;
}

logcat::PaintView searched(const std::string& i_text, const bool i_regex,
                           const std::string& i_pattern) {
  logcat::PaintView view;
  view.search = logcat::ActiveSearch{i_text, i_regex, {i_pattern, true}};
  return view;
}

// The texts that the paints cover, with the hue of each.
using Painted = std::vector<std::pair<std::string, ui::UserHue>>;

Painted paintedOf(const std::vector<ui::TextPaint>& i_paints,
                  const std::string_view i_text) {
  Painted painted;
  for (const ui::TextPaint& paint : i_paints) {
    painted.emplace_back(i_text.substr(paint.span.offset, paint.span.length),
                         paint.look.color.hue);
  }
  return painted;
}

Painted paintedOf(WindowLogPainter& o_painter, const std::string& i_message) {
  return paintedOf(
      o_painter.row(rowOf(i_message), logcat::PAINT_PANEL_SEARCH).spans,
      i_message);
}

}  // namespace

TEST_CASE("WindowLogPainter: the example colors the groups of the search") {
  plugin::PluginHost host({EXAMPLES});
  // The other examples of the folder paint nothing.
  size_t found = 0U;
  for (const auto& each : host.plugins()) {
    REQUIRE_FALSE(each->error());
    found += each->manifest().name == "search-groups" ? 1U : 0U;
  }
  REQUIRE(found == 1U);
  WindowLogPainter painter(host, {});
  const auto cyan = ui::USER_HUE_CYAN;
  const auto orange = ui::USER_HUE_ORANGE;

  SECTION("capture groups") {
    painter.see(searched("(took) (\\d+)ms", true, "(took) (\\d+)ms"));
    CHECK(paintedOf(painter, "it took 12ms") ==
          Painted{{"took", cyan}, {"12", orange}});
    const std::span<const ui::TextPaint> query = painter.query();
    CHECK(paintedOf({query.begin(), query.end()}, "(took) (\\d+)ms") ==
          Painted{{"(took)", cyan}, {"(\\d+)", orange}});
    // Not in the log panel.
    CHECK(painter.row(rowOf("it took 12ms"), logcat::PAINT_PANEL_LOG)
              .spans.empty());
  }

  SECTION("plain branches") {
    painter.see(searched("App|Data", true, "App|Data"));
    CHECK(paintedOf(painter, "data of an app") ==
          Painted{{"data", orange}, {"app", cyan}});
    CHECK(painter.query().size() == 2U);
  }

  SECTION("Re off: the whole search is one group") {
    painter.see(searched("app|data", false, "app\\W+data"));
    CHECK(paintedOf(painter, "app data") == Painted{{"app data", cyan}});
    CHECK(painter.query().size() == 1U);
  }

  SECTION("no groups") {
    painter.see(searched("took \\d+", true, "took \\d+"));
    CHECK(paintedOf(painter, "it took 12").empty());
    CHECK(painter.query().empty());
  }

  SECTION("a new search and a plugin turned off drop what is kept") {
    painter.see(searched("a", true, "a"));
    CHECK(paintedOf(painter, "abc").empty());
    painter.see(searched("(b)", true, "(b)"));
    CHECK(paintedOf(painter, "abc") == Painted{{"b", cyan}});
    host.setOff("search-groups", true);
    CHECK(paintedOf(painter, "abc").empty());
    CHECK(painter.query().empty());
  }
}

}  // namespace iv::apps
