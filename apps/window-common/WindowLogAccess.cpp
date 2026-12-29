#include "WindowLogAccess.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/logcat/api/RowText.h"

namespace iv::apps {
namespace {

// The two lists of the fields are in the same order.
static_assert(static_cast<int>(plugin::QUICK_SLOT_MAX) ==
              static_cast<int>(logcat::QUICK_FIELD_MAX));
static_assert(static_cast<int>(plugin::QUICK_SLOT_MESSAGE) ==
              static_cast<int>(logcat::QUICK_FIELD_MESSAGE));

constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";
static_assert(LEVEL_LETTERS.size() == logcat::LOG_LEVEL_MAX);

// MSVC does not read "logcat::Predicate::*" in a template argument, so the
// class has a name of one part here.
using Predicate = logcat::Predicate;
constexpr std::array<std::optional<logcat::TextMatch> Predicate::*,
                     plugin::QUICK_SLOT_MAX>
    MEMBERS{&Predicate::pid, &Predicate::tid, &Predicate::tag,
            &Predicate::message};

std::optional<int64_t> numberOf(const std::string_view i_text) {
  int64_t number = 0;
  const auto [end, error] =
      std::from_chars(i_text.data(), i_text.data() + i_text.size(), number);
  return error == std::errc() && end == i_text.data() + i_text.size()
             ? std::optional(number)
             : std::nullopt;
}

plugin::LogFoundLine lineOf(const logcat::Row& i_row) {
  const auto text = [&i_row](const logcat::TextRange& i_range) {
    return std::string(logcat::RowText::of(i_row, i_range));
  };
  plugin::LogFoundLine line;
  line.time = logcat::RowText::time(i_row);
  line.pid = numberOf(logcat::RowText::of(i_row, i_row.pid));
  line.tid = numberOf(logcat::RowText::of(i_row, i_row.tid));
  line.level = text(i_row.levelText);
  line.tag = text(i_row.tag);
  line.message = text(i_row.message);
  line.text = i_row.line;
  return line;
}

plugin::LogScanFailure noLog() { return {"no log", {}}; }

}  // namespace

WindowLogAccess::WindowLogAccess(
    logcat::ScanGate& o_gate, plugin::PluginHost& o_host,
    std::function<const logcat::AppState&()> i_read,
    std::function<void(logcat::AppMsg)> i_send)
    : m_gate(o_gate),
      m_host(o_host),
      m_read(std::move(i_read)),
      m_send(std::move(i_send)) {
  m_host.setLogAccess(this);
}

WindowLogAccess::~WindowLogAccess() { m_host.setLogAccess(nullptr); }

std::expected<uint64_t, plugin::LogScanFailure> WindowLogAccess::count(
    const plugin::LogIdKind i_kind) {
  if (mark().lines == 0U) {
    return std::unexpected(noLog());
  }
  return m_gate
      .count(
          {.id = i_kind == plugin::LOG_ID_KIND_TID ? logcat::TAG_COUNT_ID_TID
                                                   : logcat::TAG_COUNT_ID_PID},
          [this](logcat::ScanDone i_done) { finish(std::move(i_done), true); })
      .transform_error([](const logcat::RequestError& i_error) {
        return plugin::LogScanFailure{"failed", i_error.error.message};
      });
}

std::expected<uint64_t, plugin::LogScanFailure> WindowLogAccess::find(
    const plugin::LogFind& i_find) {
  if (mark().lines == 0U) {
    return std::unexpected(noLog());
  }
  logcat::FindLines request;
  request.limit = i_find.limit;
  for (size_t slot = 0U; slot < MEMBERS.size(); ++slot) {
    if (const auto& pattern = i_find.patterns.at(slot)) {
      request.where.*MEMBERS.at(slot) =
          logcat::TextMatch{pattern->pattern, pattern->ignoreCase};
    }
  }
  for (const char letter : i_find.levels) {
    request.where.levels = static_cast<logcat::LevelMask>(
        request.where.levels | (1U << LEVEL_LETTERS.find(letter)));
  }
  return m_gate
      .find(
          std::move(request),
          [this](logcat::ScanDone i_done) { finish(std::move(i_done), false); })
      .transform_error([](const logcat::RequestError& i_error) {
        return plugin::LogScanFailure{"failed", i_error.error.message};
      });
}

void WindowLogAccess::forget(const uint64_t i_ticket) {
  m_gate.forget(i_ticket);
}

plugin::LogMark WindowLogAccess::mark() const {
  // The gate hears of a load at its first lines. Until then, the app knows
  // already that the log before is gone.
  const uint64_t run = m_read().run;
  const logcat::ScanGate::Loaded& loaded = m_gate.loaded();
  return {run, loaded.run == run ? loaded.lineCount : 0U};
}

plugin::QuickTexts WindowLogAccess::quickFilter() const {
  plugin::QuickTexts texts;
  const logcat::Predicate& quick = m_read().filters.quick;
  for (size_t slot = 0U; slot < MEMBERS.size(); ++slot) {
    if (const auto& match = quick.*MEMBERS.at(slot)) {
      texts.at(slot) = match->pattern;
    }
  }
  return texts;
}

void WindowLogAccess::setQuickFilter(const plugin::QuickTexts& i_texts) {
  const logcat::FiltersState& filters = m_read().filters;
  logcat::Predicate quick = filters.quick;
  std::vector<logcat::QuickField> changed;
  for (size_t slot = 0U; slot < MEMBERS.size(); ++slot) {
    const std::optional<std::string>& text = i_texts.at(slot);
    std::optional<logcat::TextMatch>& match = quick.*MEMBERS.at(slot);
    if (!text || *text == (match ? match->pattern : std::string())) {
      continue;
    }
    // The case button of the field stays as it is.
    const bool ignoreCase =
        match ? match->ignoreCase : !filters.quickMatchCase.at(slot);
    match.reset();
    if (!text->empty()) {
      match = logcat::TextMatch{*text, ignoreCase};
    }
    changed.push_back(static_cast<logcat::QuickField>(slot));
  }
  if (changed.empty()) {
    return;
  }
  m_send(logcat::ToFilters{
      logcat::QuickEdited{quick.pid, quick.tid, quick.tag, quick.message}});
  for (const logcat::QuickField field : changed) {
    m_send(logcat::ToFilters{logcat::QuickCommitted{field}});
  }
}

void WindowLogAccess::finish(logcat::ScanDone i_done, const bool i_isCount) {
  plugin::LogScanDone done{.ticket = i_done.ticket,
                           .mark = {i_done.run, i_done.lineCount},
                           .cut = i_done.cut,
                           .result = {}};
  if (i_done.error) {
    // The engine says so of a log that was replaced during the scan.
    const bool isClosed = i_done.error->code == base::ERROR_CODE_NOT_FOUND;
    done.result = plugin::LogScanFailure{isClosed ? "closed" : "failed",
                                         i_done.error->message};
  } else if (i_isCount) {
    std::vector<plugin::LogTagCount> counts;
    counts.reserve(i_done.tags.size());
    for (logcat::TagCount& tag : i_done.tags) {
      counts.push_back({std::move(tag.tag), tag.lines, std::move(tag.ids),
                        std::move(tag.idLines)});
    }
    done.result = std::move(counts);
  } else {
    std::vector<plugin::LogFoundLine> lines;
    lines.reserve(i_done.rows.size());
    for (const logcat::Row& row : i_done.rows) {
      lines.push_back(lineOf(row));
    }
    done.result = std::move(lines);
  }
  m_host.finishScan(std::move(done));
}

}  // namespace iv::apps
