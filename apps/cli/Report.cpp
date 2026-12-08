#include "Report.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <iterator>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/logcat/core/FilterMarker.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::cli {
namespace {

// How each file is read, if any cache is used: "cache: built, sealed".
void printCaches(const logcat::CacheChecked& i_checked) {
  constexpr std::array<std::string_view, logcat::CACHE_STATE_MAX> NAMES = {
      "sealed", "resumed", "built", "followed", "text"};
  std::string text;
  bool any = false;
  for (const logcat::CacheState state : i_checked.files) {
    text += text.empty() ? "" : ", ";
    text += NAMES.at(state);
    any = any || state != logcat::CACHE_STATE_TEXT;
  }
  if (any) {
    std::println("cache: {}", text);
  }
}

// " [filters 1,3]", or nothing if there are none.
std::string toText(const std::vector<logcat::FilterId>& i_ids) {
  std::string text;
  for (const logcat::FilterId id : i_ids) {
    text += std::format("{}{}", text.empty() ? " [filters " : ",", id);
  }
  if (!text.empty()) {
    text += ']';
  }
  return text;
}

// The color and positive filters, in the order given: those a row is marked
// with.
std::vector<logcat::Filter> markingOf(
    const std::optional<logcat::FilterSet>& i_filters) {
  std::vector<logcat::Filter> marking;
  if (i_filters) {
    std::ranges::copy_if(i_filters->filters, std::back_inserter(marking),
                         [](const logcat::Filter& i_filter) {
                           return i_filter.kind != logcat::FILTER_KIND_NEGATIVE;
                         });
  }
  return marking;
}

// The load an event belongs to, or 0 if it belongs to none.
uint64_t runOf(const logcat::Event& i_event) {
  return std::visit(
      [](const auto& i_one) -> uint64_t {
        if constexpr (requires { i_one.run; }) {
          return i_one.run;
        } else {
          return 0U;
        }
      },
      i_event);
}

}  // namespace

int32_t Report::follow(logcat::Engine& i_engine,
                       std::counting_semaphore<>& i_wake,
                       const Options& i_options) {
  // The engine never sees a color filter, so the rows are marked here.
  auto marker = logcat::FilterMarker::create(markingOf(i_options.filters));
  if (!marker) {
    std::println(stderr, "iv_cli: filter {}: {}",
                 marker.error().filterId.value_or(0U),
                 marker.error().error.message);
    return EXIT_FAILURE;
  }
  int32_t status = EXIT_SUCCESS;
  uint64_t lineCount = 0U;
  uint64_t rowCount = 0U;
  uint64_t hitCount = 0U;
  while (true) {
    i_wake.acquire();
    for (const logcat::Event& event : i_engine.drain()) {
      // What the engine says of the layers before there is a load is not about
      // the files.
      if (runOf(event) == 0U) {
        continue;
      }
      if (const auto* const checked =
              std::get_if<logcat::CacheChecked>(&event)) {
        printCaches(*checked);
      } else if (const auto* const progress =
                     std::get_if<logcat::LoadProgress>(&event)) {
        lineCount = progress->lineCount;
      } else if (const auto* const panel =
                     std::get_if<logcat::PanelProgress>(&event)) {
        // The search is the second view of its panel: the first is that of the
        // run before any search.
        if (panel->panel == logcat::PANEL_LOG) {
          rowCount = panel->rowCount;
        } else if (panel->view > 0U) {
          hitCount = panel->rowCount;
        }
      } else if (const auto* const failure =
                     std::get_if<logcat::EngineError>(&event)) {
        status = EXIT_FAILURE;
        printError(failure->fileIndex, failure->error, i_options.paths);
        if (!failure->fileIndex) {
          return status;  // the load has stopped
        }
      } else if (std::holds_alternative<logcat::LoadFinished>(event)) {
        std::println("files: {}", i_options.paths.size());
        std::println("lines: {}", lineCount);
        std::println("rows: {}", rowCount);
        if (i_options.search) {
          if (!send(i_engine, searchOf(*i_options.search))) {
            return EXIT_FAILURE;
          }
        } else if (!i_options.rows) {
          return status;
        } else if (!send(i_engine, *i_options.rows)) {
          return EXIT_FAILURE;
        }
      } else if (const auto* const panelFailure =
                     std::get_if<logcat::PanelError>(&event)) {
        status = EXIT_FAILURE;
        printError(panelFailure->fileIndex, panelFailure->error,
                   i_options.paths);
        if (!panelFailure->fileIndex) {
          return status;  // the search has stopped
        }
      } else if (const auto* const finished =
                     std::get_if<logcat::PanelFinished>(&event);
                 finished != nullptr &&
                 finished->panel == logcat::PANEL_SEARCH &&
                 finished->view > 0U) {
        std::println("hits: {}", hitCount);
        if (!i_options.rows) {
          return status;
        }
        if (!send(i_engine, logcat::FetchRows{i_options.rows->start,
                                              i_options.rows->count, 0U,
                                              logcat::PANEL_SEARCH})) {
          return EXIT_FAILURE;
        }
      } else if (const auto* const ready =
                     std::get_if<logcat::RowsReady>(&event)) {
        print(ready->rows, i_options.paths, *marker);
        return status;
      }
    }
  }
}

logcat::Request Report::searchOf(const logcat::TextMatch& i_pattern) {
  logcat::Predicate when;
  when.line = i_pattern;
  return logcat::SetLayer{
      logcat::LAYER_SEARCH,
      {logcat::Filter{0U, logcat::FILTER_KIND_POSITIVE, true, when}},
      logcat::LAYER_EXTENT_ALL};
}

bool Report::send(logcat::Engine& i_engine, logcat::Request i_request) {
  const bool search = std::holds_alternative<logcat::SetLayer>(i_request);
  const auto sent = i_engine.post(std::move(i_request));
  if (!sent) {
    std::println(stderr, "iv_cli: {}{}", search ? "search: " : "",
                 sent.error().error.message);
  }
  return sent.has_value();
}

void Report::printError(const std::optional<uint32_t> i_fileIndex,
                        const base::Error& i_error,
                        const std::span<const std::filesystem::path> i_paths) {
  if (i_fileIndex) {
    std::println(stderr, "iv_cli: {}: {}",
                 base::PathText::utf8(i_paths[*i_fileIndex]), i_error.message);
  } else {
    std::println(stderr, "iv_cli: {}", i_error.message);
  }
}

void Report::print(const std::vector<logcat::Row>& i_rows,
                   const std::span<const std::filesystem::path> i_paths,
                   logcat::FilterMarker& o_marker) {
  for (const logcat::Row& row : i_rows) {
    std::println(
        "{}:{}: {}{}", base::PathText::utf8(i_paths[row.id.segment]),
        row.id.line + 1U, row.line,
        toText(o_marker.matching(logcat::LogLineParser::read(row.line))));
  }
}

}  // namespace iv::cli
