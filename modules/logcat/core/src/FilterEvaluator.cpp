#include "iv/logcat/core/FilterEvaluator.h"

#include <algorithm>
#include <format>
#include <set>
#include <utility>

#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/core/LogLineReconstructor.h"

namespace iv::logcat {
namespace {

// A field that can hold a pattern: where a predicate has it, and a line. The
// whole line has no member: it is the search line (LogLineReconstructor).
struct Field {
  std::optional<TextMatch> Predicate::* match;
  std::string_view LogLine::* text;
};

// The shortest first, so that they are searched first.
constexpr std::array FIELDS{
    Field{&Predicate::pid, &LogLine::pid},
    Field{&Predicate::tid, &LogLine::tid},
    Field{&Predicate::tag, &LogLine::tag},
    Field{&Predicate::message, &LogLine::message},
    Field{&Predicate::line, nullptr},
};

static_assert(COLUMN_PID == 0U && COLUMN_TID == 1U && COLUMN_TAG == 2U,
              "the columns are the first fields of a predicate");
constexpr size_t MESSAGE_FIELD = 3U;
constexpr size_t LINE_FIELD = 4U;  // the search line

size_t patternCount(const Predicate& i_predicate) {
  return static_cast<size_t>(
      std::ranges::count_if(FIELDS, [&i_predicate](const Field& i_field) {
        return (i_predicate.*i_field.match).has_value();
      }));
}

}  // namespace

std::string_view FilterEvaluator::textOf(const size_t i_field,
                                         LineSearch& o_search) {
  if (FIELDS.at(i_field).text != nullptr) {
    return o_search.line.*FIELDS.at(i_field).text;
  }
  if (!o_search.rowBuilt) {
    LogLineReconstructor::build(o_search.line, o_search.row);
    o_search.rowBuilt = true;
  }
  return o_search.row;
}

std::expected<FilterEvaluator, FilterError> FilterEvaluator::create(
    const std::span<const Filter> i_layer) {
  std::set<FilterId> ids;
  for (const Filter& filter : i_layer) {
    if (!ids.insert(filter.id).second) {
      return std::unexpected(
          FilterError{filter.id,
                      {base::ERROR_CODE_INVALID_ARGUMENT,
                       std::format("two filters have the id {}", filter.id)}});
    }
  }

  // isVisible needs the negative and positive filters.
  Patterns shownPatterns;
  std::vector<Rule> negatives;
  std::vector<Rule> positives;
  Patterns plainNegatives;
  Patterns plainPositives;
  bool hasPositives = false;
  for (const Filter& filter : i_layer) {
    if (!filter.enabled) {
      continue;
    }
    if (filter.kind == FILTER_KIND_COLOR) {
      continue;
    }
    const bool negative = filter.kind == FILTER_KIND_NEGATIVE;
    hasPositives = hasPositives || !negative;
    if (isPlain(filter.when)) {
      // Only its pattern is needed, not the rule.
      addRule(filter.when, filter.id,
              negative ? plainNegatives : plainPositives);
    } else {
      (negative ? negatives : positives)
          .push_back(addRule(filter.when, filter.id, shownPatterns));
    }
  }
  auto shownNegatives = compile(plainNegatives);
  if (!shownNegatives) {
    return std::unexpected(std::move(shownNegatives.error()));
  }
  auto shownPositives = compile(plainPositives);
  if (!shownPositives) {
    return std::unexpected(std::move(shownPositives.error()));
  }
  auto shown = compile(shownPatterns);
  if (!shown) {
    return std::unexpected(std::move(shown.error()));
  }
  FilterEvaluator evaluator(std::move(*shownNegatives),
                            std::move(*shownPositives), std::move(*shown));
  for (const Filter& filter : i_layer) {
    if (!filter.enabled || filter.kind == FILTER_KIND_COLOR) {
      continue;
    }
    const Predicate& when = filter.when;
    ColumnSet& needs = evaluator.m_needs;
    needs.fields[COLUMN_PID] = needs.fields[COLUMN_PID] || when.pid.has_value();
    needs.fields[COLUMN_TID] = needs.fields[COLUMN_TID] || when.tid.has_value();
    needs.fields[COLUMN_TAG] = needs.fields[COLUMN_TAG] || when.tag.has_value();
    needs.messages = needs.messages || when.message.has_value();
    if (when.line) {
      // The search line is made of every field.
      needs.fields = {true, true, true};
      needs.messages = true;
      needs.clocks = true;
      evaluator.m_needsRows = true;
    }
    needs.clocks = needs.clocks || when.time.has_value();
  }
  evaluator.m_messagePlainNegatives =
      MessagePatterns(plainNegatives.matches[MESSAGE_FIELD]);
  evaluator.m_messagePlainPositives =
      MessagePatterns(plainPositives.matches[MESSAGE_FIELD]);
  evaluator.m_messageShown =
      MessagePatterns(shownPatterns.matches[MESSAGE_FIELD]);
  evaluator.m_rowPlainNegatives =
      RowPatterns(plainNegatives.matches[LINE_FIELD]);
  evaluator.m_rowPlainPositives =
      RowPatterns(plainPositives.matches[LINE_FIELD]);
  evaluator.m_rowShown = RowPatterns(shownPatterns.matches[LINE_FIELD]);
  evaluator.m_negatives = std::move(negatives);
  evaluator.m_positives = std::move(positives);
  evaluator.m_hasPositives = hasPositives;
  return evaluator;
}

FilterEvaluator::FilterEvaluator(Matchers i_plainNegatives,
                                 Matchers i_plainPositives, Matchers i_shown)
    : m_plainNegatives(std::move(i_plainNegatives)),
      m_plainPositives(std::move(i_plainPositives)),
      m_shown(std::move(i_shown)) {}

bool FilterEvaluator::mayPass(const std::span<const Filter> i_layer,
                              const BlockSummary& i_summary) {
  bool anyPositive = false;
  for (const Filter& filter : i_layer) {
    if (!filter.enabled || filter.kind != FILTER_KIND_POSITIVE) {
      continue;  // only a positive filter can let a line through
    }
    anyPositive = true;
    // A filter on no level, or on one the block has, may match a line.
    if (filter.when.levels == 0U ||
        (filter.when.levels & i_summary.levels) != 0U) {
      return true;
    }
  }
  return !anyPositive;
}

bool FilterEvaluator::isVisible(const LogLine& i_line) {
  LineSearch search{i_line, m_shown, m_row};
  if (anyFound(m_plainNegatives, search) || anyMatches(m_negatives, search)) {
    return false;
  }
  return !m_hasPositives || anyFound(m_plainPositives, search) ||
         anyMatches(m_positives, search);
}

FilterEvaluator::Rule FilterEvaluator::addRule(const Predicate& i_predicate,
                                               const FilterId i_id,
                                               Patterns& o_patterns) {
  static_assert(FIELDS.size() == FIELD_COUNT);
  Rule rule{i_id, i_predicate.levels, i_predicate.time, {}};
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<TextMatch>& match = i_predicate.*FIELDS[field].match;
    if (match) {
      rule.patterns[field] = o_patterns.matches[field].size();
      o_patterns.matches[field].push_back(*match);
      o_patterns.owners[field].push_back(i_id);
    }
  }
  return rule;
}

std::expected<FilterEvaluator::Matchers, FilterError> FilterEvaluator::compile(
    const Patterns& i_patterns) {
  Matchers matchers;
  matchers.fields.reserve(FIELD_COUNT);
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    auto matcher = TextMatcher::create(i_patterns.matches[field]);
    if (!matcher) {
      return std::unexpected(
          FilterError{i_patterns.owners[field][matcher.error().index],
                      std::move(matcher.error().error)});
    }
    matchers.fields.push_back(std::move(*matcher));
  }
  return matchers;
}

bool FilterEvaluator::matches(const Rule& i_rule, LineSearch& o_search) {
  Matchers& matchers = o_search.matchers;
  // The level comes first, as it costs next to nothing.
  if (i_rule.levels != 0U &&
      (i_rule.levels & (1U << o_search.line.level)) == 0U) {
    return false;
  }
  if (i_rule.time && !isInTime(*i_rule.time, o_search.line)) {
    return false;
  }
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<size_t> pattern = i_rule.patterns[field];
    if (!pattern) {
      continue;
    }
    // A condition on a field the line leaves empty does not match.
    const std::string_view text = textOf(field, o_search);
    if (text.empty()) {
      return false;
    }
    if (!o_search.searched[field]) {
      matchers.fields[field].findAll(text, matchers.found[field]);
      o_search.searched[field] = true;
    }
    if (matchers.found[field][*pattern] == 0U) {
      return false;
    }
  }
  return true;
}

bool FilterEvaluator::anyMatches(const std::span<const Rule> i_rules,
                                 LineSearch& o_search) {
  return std::ranges::any_of(i_rules, [&o_search](const Rule& i_rule) {
    return matches(i_rule, o_search);
  });
}

bool FilterEvaluator::isPlain(const Predicate& i_predicate) {
  return i_predicate.levels == 0U && !i_predicate.time &&
         patternCount(i_predicate) == 1U;
}

bool FilterEvaluator::isInTime(const TimeLimits& i_limits,
                               const LogLine& i_line) {
  const std::optional<TimePoint> time =
      TimePoints::read({i_line.date, i_line.clockTime});
  return time && i_limits.contains(*time);
}

bool FilterEvaluator::anyFound(const Matchers& i_matchers,
                               LineSearch& o_search) {
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    if (i_matchers.fields[field].empty()) {
      continue;
    }
    // A condition on a field the line leaves empty does not match.
    const std::string_view text = textOf(field, o_search);
    if (!text.empty() && i_matchers.fields[field].matchesAny(text)) {
      return true;
    }
  }
  return false;
}

std::string_view FilterEvaluator::columnText(const size_t i_field,
                                             ColumnSearch& o_search) {
  if (i_field == MESSAGE_FIELD) {
    return o_search.block.columnMessage(o_search.line);
  }
  if (!o_search.rowBuilt) {
    LogLineReconstructor::build(
        o_search.block.columnLine(o_search.line, o_search.clock), o_search.row);
    o_search.rowBuilt = true;
  }
  return o_search.row;
}

void FilterEvaluator::buildTables(const ColumnSource& i_block) {
  for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
    const std::span<const std::string_view> dictionary =
        i_block.columnDictionary(static_cast<ColumnField>(field));
    const auto plain = [&dictionary, field](const Matchers& i_matchers,
                                            std::vector<uint8_t>& o_table) {
      o_table.assign(dictionary.size(), 0U);
      const TextMatcher& matcher = i_matchers.fields[field];
      if (matcher.empty()) {
        return;
      }
      for (size_t entry = 0U; entry < dictionary.size(); ++entry) {
        // A field a line leaves empty matches nothing.
        if (!dictionary[entry].empty() &&
            matcher.matchesAny(dictionary[entry])) {
          o_table[entry] = 1U;
        }
      }
    };
    plain(m_plainNegatives, m_tables.plainNegative[field]);
    plain(m_plainPositives, m_tables.plainPositive[field]);

    // The patterns of the shown rules on this field are numbered from 0.
    size_t count = 0U;
    for (const std::span<const Rule> rules :
         {std::span<const Rule>(m_negatives),
          std::span<const Rule>(m_positives)}) {
      for (const Rule& rule : rules) {
        if (const auto& pattern = rule.patterns[field]) {
          count = std::max(count, *pattern + 1U);
        }
      }
    }
    m_tables.shownCount[field] = count;
    std::vector<uint8_t>& table = m_tables.shown[field];
    table.assign(dictionary.size() * count, 0U);
    if (count == 0U) {
      continue;
    }
    for (size_t entry = 0U; entry < dictionary.size(); ++entry) {
      if (dictionary[entry].empty()) {
        continue;
      }
      m_shown.fields[field].findAll(dictionary[entry], m_shown.found[field]);
      std::copy_n(m_shown.found[field].begin(), count,
                  table.begin() + static_cast<std::ptrdiff_t>(entry * count));
    }
  }
}

bool FilterEvaluator::columnMatches(
    const Rule& i_rule, ColumnSearch& o_search,
    const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers) {
  // The level comes first, as it costs next to nothing.
  if (i_rule.levels != 0U && (i_rule.levels & (1U << o_search.level)) == 0U) {
    return false;
  }
  if (i_rule.time &&
      (o_search.level == LOG_LEVEL_UNKNOWN ||
       !isInTime(*i_rule.time,
                 o_search.block.columnLine(o_search.line, o_search.clock)))) {
    return false;
  }
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<size_t> pattern = i_rule.patterns[field];
    if (!pattern) {
      continue;
    }
    if (field < COLUMN_FIELD_MAX) {
      // A line that is not logcat has no such field, and an empty one has a
      // dictionary entry that nothing was found in.
      const uint32_t number = i_numbers[field][o_search.line];
      if (number == NO_FIELD_NUMBER ||
          m_tables.shown[field][number * m_tables.shownCount[field] +
                                *pattern] == 0U) {
        return false;
      }
      continue;
    }
    if (field == MESSAGE_FIELD || field == LINE_FIELD) {
      // A plan may know without the engine: a literal found or not, or no atom.
      const Answer answer = field == MESSAGE_FIELD
                                ? m_messageShown.ask(*pattern, o_search.line)
                                : m_rowShown.ask(*pattern, o_search.line);
      if (answer == Answer::ANSWER_NO) {
        return false;
      }
      if (answer == Answer::ANSWER_YES) {
        continue;
      }
    }
    const std::string_view text = columnText(field, o_search);
    if (text.empty()) {
      return false;
    }
    if (!o_search.searched[field]) {
      o_search.matchers.fields[field].findAll(text,
                                              o_search.matchers.found[field]);
      o_search.searched[field] = true;
    }
    if (o_search.matchers.found[field][*pattern] == 0U) {
      return false;
    }
  }
  return true;
}

bool FilterEvaluator::columnAnyFound(
    const Matchers& i_matchers, const MessagePatterns& i_message,
    const RowPatterns& i_row,
    const std::array<std::vector<uint8_t>, COLUMN_FIELD_MAX>& i_tables,
    ColumnSearch& o_search,
    const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers) {
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    if (i_matchers.fields[field].empty()) {
      continue;
    }
    if (field < COLUMN_FIELD_MAX) {
      const uint32_t number = i_numbers[field][o_search.line];
      if (number != NO_FIELD_NUMBER && i_tables[field][number] != 0U) {
        return true;
      }
      continue;
    }
    if (field == MESSAGE_FIELD || field == LINE_FIELD) {
      const Answer answer = field == MESSAGE_FIELD
                                ? i_message.askAny(o_search.line)
                                : i_row.askAny(o_search.line);
      if (answer == Answer::ANSWER_YES) {
        return true;
      }
      if (answer == Answer::ANSWER_NO) {
        continue;
      }
    }
    const std::string_view text = columnText(field, o_search);
    if (!text.empty() && i_matchers.fields[field].matchesAny(text)) {
      return true;
    }
  }
  return false;
}

bool FilterEvaluator::columnVisible(
    ColumnSearch& o_search,
    const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers) {
  const auto anyMatches = [&](const std::span<const Rule> i_rules) {
    return std::ranges::any_of(i_rules, [&](const Rule& i_rule) {
      return columnMatches(i_rule, o_search, i_numbers);
    });
  };
  if (columnAnyFound(m_plainNegatives, m_messagePlainNegatives,
                     m_rowPlainNegatives, m_tables.plainNegative, o_search,
                     i_numbers) ||
      anyMatches(m_negatives)) {
    return false;
  }
  return !m_hasPositives ||
         columnAnyFound(m_plainPositives, m_messagePlainPositives,
                        m_rowPlainPositives, m_tables.plainPositive, o_search,
                        i_numbers) ||
         anyMatches(m_positives);
}

bool FilterEvaluator::anyLinePossible(const bool i_tables) const {
  // A negative filter only hides lines: with no positive one, lines may pass.
  if (!m_hasPositives) {
    return true;
  }
  // Whether the dictionary of a field has a text that its table says is found.
  const auto found = [](const std::vector<uint8_t>& i_table,
                        const size_t i_stride, const size_t i_offset) {
    for (size_t at = i_offset; at < i_table.size(); at += i_stride) {
      if (i_table[at] != 0U) {
        return true;
      }
    }
    return false;
  };
  // The plain positive filters: any one pattern on one field.
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    if (m_plainPositives.fields[field].empty()) {
      continue;
    }
    if (field < COLUMN_FIELD_MAX) {
      if (!i_tables || found(m_tables.plainPositive[field], 1U, 0U)) {
        return true;
      }
    } else if (field == MESSAGE_FIELD) {
      if (m_messagePlainPositives.anyPossible()) {
        return true;
      }
    } else if (m_rowPlainPositives.anyPossible()) {
      return true;
    }
  }
  // The others: all that a filter asks for must be possible.
  for (const Rule& rule : m_positives) {
    bool possible = true;
    for (size_t field = 0U; field < FIELD_COUNT && possible; ++field) {
      const std::optional<size_t> pattern = rule.patterns[field];
      if (!pattern) {
        continue;
      }
      if (field < COLUMN_FIELD_MAX) {
        possible = !i_tables || found(m_tables.shown[field],
                                      m_tables.shownCount[field], *pattern);
      } else if (field == MESSAGE_FIELD) {
        possible = m_messageShown.possible(*pattern);
      } else {
        possible = m_rowShown.possible(*pattern);
      }
    }
    if (possible) {
      return true;
    }
  }
  return false;
}

std::expected<void, base::Error> FilterEvaluator::evaluate(
    const ColumnSource& i_block, const std::span<const uint64_t> i_alive,
    std::vector<uint64_t>& o_bits) {
  if (!i_block.columnsDecoded().has(m_needs)) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                    "the block has not decoded a column the filters need"});
  }
  if (m_needs.messages) {
    // The messages of the block, for the patterns on them, as one text. The
    // plans are used where enough of the lines are looked at to be worth it.
    const MessageBlock messages(i_block.columnMessages(),
                                i_block.columnMessageStarts(),
                                i_block.columnMessageEnds());
    const size_t looked = i_alive.empty()
                              ? messages.lineCount()
                              : static_cast<size_t>(LineBits::count(i_alive));
    m_messagePlainNegatives.prepare(messages, looked, m_messageStats);
    m_messagePlainPositives.prepare(messages, looked, m_messageStats);
    m_messageShown.prepare(messages, looked, m_messageStats);
    // The search lines need the other columns as well, which are all decoded
    // when a pattern is on them.
    if (m_needsRows) {
      m_rowPlainNegatives.prepare(i_block, messages, looked, m_rowStats);
      m_rowPlainPositives.prepare(i_block, messages, looked, m_rowStats);
      m_rowShown.prepare(i_block, messages, looked, m_rowStats);
    }
  }
  // The fields with a dictionary are asked once for each of its texts, which
  // is as much work as many lines: so first see whether the messages alone say
  // that no line can pass, and then whether the dictionaries do.
  if (!anyLinePossible(false)) {
    ++m_rejectedBlocks;
    return {};
  }
  buildTables(i_block);
  if (!anyLinePossible(true)) {
    ++m_rejectedBlocks;
    return {};
  }
  std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX> numbers;
  for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
    numbers[field] = i_block.columnNumbers(static_cast<ColumnField>(field));
  }
  const std::span<const uint8_t> levels = i_block.columnLevels();
  const size_t count = std::min(i_block.columnLineCount(), o_bits.size() * 64U);
  ColumnSearch search{i_block, 0U, 0U, m_row, m_shown};
  for (size_t line = 0U; line < count; ++line) {
    if (!i_alive.empty() &&
        (line / 64U >= i_alive.size() || !LineBits::test(i_alive, line))) {
      continue;
    }
    search.line = line;
    search.level = levels[line];
    search.rowBuilt = false;
    search.searched = {};
    if (columnVisible(search, numbers)) {
      LineBits::set(o_bits, line);
    }
  }
  return {};
}

}  // namespace iv::logcat
