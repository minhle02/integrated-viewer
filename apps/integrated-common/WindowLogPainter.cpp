#include "WindowLogPainter.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <memory>
#include <string_view>
#include <utility>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "iv/logcat/core/RegexGroups.h"
#include "iv/logcat/core/TextFinder.h"

namespace iv::apps {
namespace {

// The two lists of the fields of a row are in the same order.
static_assert(static_cast<int>(plugin::LOG_FIELD_MAX) ==
              static_cast<int>(logcat::SHOWN_FIELD_MAX));
static_assert(static_cast<int>(plugin::LOG_FIELD_MESSAGE) ==
              static_cast<int>(logcat::SHOWN_FIELD_MESSAGE));

constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";
static_assert(LEVEL_LETTERS.size() == logcat::LOG_LEVEL_MAX);

// Finds as the app does.
class Matcher final : public plugin::LogMatcher {
 public:
  // With i_wholeIsGroup, the one group of each match is the match. A pattern
  // that is not right finds nothing.
  Matcher(const logcat::TextMatch& i_match, const bool i_wholeIsGroup)
      : m_wholeIsGroup(i_wholeIsGroup) {
    if (auto finder = logcat::TextFinder::create(i_match)) {
      m_finder = std::move(*finder);
    }
  }

  void matches(const std::string_view i_text, const size_t i_from,
               std::vector<plugin::LogMatch>& o_matches) const override {
    if (!m_finder) {
      return;
    }
    const auto range = [](const logcat::MatchSpan& i_span) {
      return plugin::LogRange{i_span.offset, i_span.length};
    };
    std::vector<logcat::GroupMatch> found;
    m_finder->findGroups(i_text, i_from, found);
    for (const logcat::GroupMatch& match : found) {
      plugin::LogMatch made{range(match.whole), {}};
      if (m_wholeIsGroup) {
        made.groups.emplace_back(made.whole);
      } else {
        made.groups.reserve(match.groups.size());
        for (const auto& group : match.groups) {
          made.groups.push_back(group ? std::optional(range(*group))
                                      : std::nullopt);
        }
      }
      o_matches.push_back(std::move(made));
    }
  }

 private:
  std::optional<logcat::TextFinder> m_finder;
  bool m_wholeIsGroup;
};

std::optional<plugin::LogQuery> queryOf(
    const std::optional<logcat::TextMatch>& i_match) {
  if (!i_match) {
    return std::nullopt;
  }
  plugin::LogQuery query;
  query.pattern = i_match->pattern;
  query.ignoreCase = i_match->ignoreCase;
  query.matcher = std::make_shared<Matcher>(*i_match, false);
  return query;
}

// With Re on, the groups are those of the expression, or its plain branches.
// With Re off, the whole search is one group.
plugin::LogQuery searchOf(const logcat::ActiveSearch& i_search) {
  plugin::LogQuery query;
  query.pattern = i_search.pattern.pattern;
  query.ignoreCase = i_search.pattern.ignoreCase;
  query.text = i_search.text;
  query.regex = i_search.regex;
  logcat::TextMatch match = i_search.pattern;
  if (i_search.regex) {
    logcat::PatternGroups found = logcat::RegexGroups::of(i_search.text);
    for (const logcat::MatchSpan& group : found.groups) {
      query.groups.push_back({group.offset, group.length});
    }
    if (found.branched) {
      match.pattern = std::move(*found.branched);
    }
  } else {
    query.groups = {{0U, static_cast<uint32_t>(i_search.text.size())}};
  }
  query.matcher = std::make_shared<Matcher>(match, !i_search.regex);
  return query;
}

plugin::LogFilterView filterOf(const logcat::Predicate& i_when) {
  plugin::LogFilterView view;
  for (size_t level = 1U; level < LEVEL_LETTERS.size(); ++level) {
    if ((i_when.levels & (1U << level)) != 0U) {
      view.levels.emplace_back(1U, LEVEL_LETTERS[level]);
    }
  }
  view.pid = queryOf(i_when.pid);
  view.tid = queryOf(i_when.tid);
  view.tag = queryOf(i_when.tag);
  view.message = queryOf(i_when.message);
  view.line = queryOf(i_when.line);
  return view;
}

plugin::LogFilterView filterOf(const logcat::FilterItem& i_item) {
  constexpr std::array<const char*, logcat::FILTER_KIND_MAX> KINDS{
      "positive", "negative", "color"};
  plugin::LogFilterView view = filterOf(i_item.filter.when);
  view.name = i_item.name;
  view.kind = KINDS.at(i_item.filter.kind);
  view.style =
      i_item.style == ui::USER_COLOR_STYLE_HIGHLIGHT ? "highlight" : "color";
  if (i_item.color) {
    std::string name = ui::UserColors::name(*i_item.color);
    // "blue-lighter" in the settings, "blue lighter" for a plugin.
    std::ranges::replace(name, '-', ' ');
    view.color = std::move(name);
  }
  return view;
}

plugin::LogContext contextOf(const logcat::PaintView& i_view) {
  plugin::LogContext context;
  if (i_view.search) {
    context.search = searchOf(*i_view.search);
  }
  context.quick = filterOf(i_view.quick);
  context.filters.reserve(i_view.filters.size());
  for (const logcat::FilterItem& item : i_view.filters) {
    context.filters.push_back(filterOf(item));
  }
  return context;
}

std::optional<int64_t> numberOf(const std::string_view i_text) {
  int64_t value = 0;
  const char* const end = std::to_address(i_text.end());
  const auto [read, error] =
      std::from_chars(std::to_address(i_text.begin()), end, value);
  if (error != std::errc{} || read != end || i_text.empty()) {
    return std::nullopt;
  }
  return value;
}

// The row as a painter reads it. o_text keeps the search line.
plugin::LogLineView lineOf(const logcat::Row& i_row, std::string& o_text) {
  logcat::ShownParts parts;
  logcat::LogLineReconstructor::build(logcat::RowText::logLine(i_row), o_text,
                                      &parts);
  plugin::LogLineView line;
  line.text = o_text;
  for (size_t field = 0U; field < line.parts.size(); ++field) {
    line.parts.at(field) = {
        static_cast<uint32_t>(parts.parts.at(field).offset),
        static_cast<uint32_t>(parts.parts.at(field).length)};
  }
  const auto part = [&line](const plugin::LogField i_field) {
    const plugin::LogRange range = line.parts.at(i_field);
    return line.text.substr(range.offset, range.length);
  };
  line.time = part(plugin::LOG_FIELD_TIME);
  line.pid = numberOf(part(plugin::LOG_FIELD_PID));
  line.tid = numberOf(part(plugin::LOG_FIELD_TID));
  line.level = part(plugin::LOG_FIELD_LEVEL);
  line.tag = part(plugin::LOG_FIELD_TAG);
  line.message = part(plugin::LOG_FIELD_MESSAGE);
  return line;
}

}  // namespace

WindowLogPainter::WindowLogPainter(plugin::PluginHost& o_host,
                                   std::function<void()> i_redraw)
    : m_host(&o_host), m_redraw(std::move(i_redraw)) {}

void WindowLogPainter::see(const logcat::PaintView& i_view) {
  if (m_view != i_view) {
    m_view = i_view;
    m_host->setLogContext(contextOf(i_view));
    forget();
  }
  follow();
}

const logcat::RowPaint& WindowLogPainter::row(
    const logcat::Row& i_row, const logcat::PaintPanel i_panel) {
  follow();
  if (!m_host->paintsLines()) {
    return m_none;
  }
  auto& rows = m_rows.at(i_panel);
  if (const auto kept = rows.find(i_row.line); kept != rows.end()) {
    return kept->second;
  }
  m_paints.clear();
  m_host->paintLine(lineOf(i_row, m_text),
                    i_panel == logcat::PAINT_PANEL_SEARCH
                        ? plugin::LOG_PANEL_SEARCH
                        : plugin::LOG_PANEL_LOG,
                    m_paints);
  logcat::RowPaint paint;
  for (const plugin::LogPaint& each : m_paints) {
    if (each.wholeRow) {
      paint.row = each.look;
      paint.spans.clear();
    } else {
      paint.spans.push_back(
          {{each.range.offset, each.range.length}, each.look});
    }
  }
  // A painter that failed in this call: the rows drawn before are stale.
  if (m_host->paintRevision() != m_revision && m_redraw) {
    m_redraw();
  }
  if (rows.size() >= MOST_KEPT) {
    rows.clear();
  }
  return rows.insert_or_assign(i_row.line, std::move(paint)).first->second;
}

std::span<const ui::TextPaint> WindowLogPainter::query() {
  follow();
  if (!m_query) {
    m_query.emplace();
    if (m_host->paintsQuery()) {
      m_paints.clear();
      m_host->paintQuery(m_paints);
      for (const plugin::LogPaint& each : m_paints) {
        m_query->push_back({{each.range.offset, each.range.length}, each.look});
      }
    }
  }
  return *m_query;
}

void WindowLogPainter::follow() {
  const uint64_t revision = m_host->paintRevision();
  if (revision != m_revision) {
    m_revision = revision;
    forget();
  }
}

void WindowLogPainter::forget() {
  for (auto& rows : m_rows) {
    rows.clear();
  }
  m_query.reset();
}

}  // namespace iv::apps
