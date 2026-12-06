#include "Report.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <iterator>
#include <optional>
#include <print>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/core/FilterMarker.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::cli {
namespace {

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
      if (const auto* const progress =
              std::get_if<logcat::LoadProgress>(&event)) {
        lineCount = progress->lineCount;
      } else if (const auto* const rows =
                     std::get_if<logcat::RowCountChanged>(&event)) {
        rowCount = rows->rowCount;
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
          if (!send(i_engine, logcat::StartSearch{*i_options.search})) {
            return EXIT_FAILURE;
          }
        } else if (!i_options.rows) {
          return status;
        } else if (!send(i_engine, *i_options.rows)) {
          return EXIT_FAILURE;
        }
      } else if (const auto* const searched =
                     std::get_if<logcat::SearchProgress>(&event)) {
        hitCount = searched->hitCount;
      } else if (const auto* const searchFailure =
                     std::get_if<logcat::SearchError>(&event)) {
        status = EXIT_FAILURE;
        printError(searchFailure->fileIndex, searchFailure->error,
                   i_options.paths);
        if (!searchFailure->fileIndex) {
          return status;  // the search has stopped
        }
      } else if (std::holds_alternative<logcat::SearchFinished>(event)) {
        std::println("hits: {}", hitCount);
        if (!i_options.rows) {
          return status;
        }
        if (!send(i_engine, logcat::FetchResults{i_options.rows->start,
                                                 i_options.rows->count})) {
          return EXIT_FAILURE;
        }
      } else if (const auto* const ready =
                     std::get_if<logcat::RowsReady>(&event)) {
        print(ready->rows, i_options.paths, *marker);
        return status;
      } else if (const auto* const results =
                     std::get_if<logcat::ResultsReady>(&event)) {
        print(results->rows, i_options.paths, *marker);
        return status;
      }
    }
  }
}

bool Report::send(logcat::Engine& i_engine, logcat::Request i_request) {
  const bool search = std::holds_alternative<logcat::StartSearch>(i_request);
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
    std::println(stderr, "iv_cli: {}: {}", i_paths[*i_fileIndex].string(),
                 i_error.message);
  } else {
    std::println(stderr, "iv_cli: {}", i_error.message);
  }
}

void Report::print(const std::vector<logcat::Row>& i_rows,
                   const std::span<const std::filesystem::path> i_paths,
                   logcat::FilterMarker& o_marker) {
  for (const logcat::Row& row : i_rows) {
    // Every row parsed when it was loaded.
    const std::optional<logcat::LogLine> parsed =
        logcat::LogLineParser::parse(row.line);
    std::println("{}:{}: {}{}", i_paths[row.id.segment].string(),
                 row.id.line + 1U, row.line,
                 parsed ? toText(o_marker.matching(*parsed)) : std::string{});
  }
}

}  // namespace iv::cli
