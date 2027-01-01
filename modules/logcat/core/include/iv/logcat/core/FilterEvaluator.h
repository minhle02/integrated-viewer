#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/BlockSummary.h"
#include "iv/logcat/core/ColumnSource.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/MessagePatterns.h"
#include "iv/logcat/core/RowPatterns.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {

// Why a list of filters cannot be used.
struct FilterError {
  std::optional<FilterId> filterId;  // the filter at fault, if one is
  base::Error error;
};

// The filters of one layer compiled to be used on lines. Patterns are searched
// together, so the cost hardly grows with the number of filters.
//
// To decide whether a line passes, filters that are one pattern and nothing
// else are only asked "does any match?", which is much cheaper than asking
// which ones do. Negative and positive ones are searched apart. Color filters
// take no part: they never show or hide a line.
//
// One thread at a time may use it, as with TextMatcher.
class FilterEvaluator {
 public:
  // Fails on a repeated id, or on a pattern that is not valid. Disabled and
  // color filters take no part, and their patterns are not checked. A negative
  // match hides a line, and if there are positive filters one of them must
  // match. No filters let every line through.
  static std::expected<FilterEvaluator, FilterError> create(
      std::span<const Filter> i_layer);

  // Whether the layer may let some line of such a block through. False means
  // that none can pass, so the block need not be read for it: the layer has
  // positive filters that are on, and each is on levels the block has no line
  // of. It needs no compiled pattern, so it is asked of the filters as they
  // are.
  static bool mayPass(std::span<const Filter> i_layer,
                      const BlockSummary& i_summary);

  // Whether the layer lets the line through.
  bool isVisible(const LogLine& i_line);

  // The same answer as isVisible for each line of a block, from its columns,
  // without building a line for each: a pattern on the PID, TID or tag is
  // tried once for each text of the block's dictionary, and a line looks its
  // answer up by number. A line is built only for one that reaches a pattern on
  // the whole row.
  //
  // i_alive has a bit for each line to look at, or is empty to look at all of
  // them. A line it leaves out is never set. o_bits, made for the lines of the
  // block, gets a bit for each line that passes; lines past its size are not
  // looked at. Fails if the block has not decoded a column in needs().
  std::expected<void, base::Error> evaluate(const ColumnSource& i_block,
                                            std::span<const uint64_t> i_alive,
                                            std::vector<uint64_t>& o_bits);

  // The columns evaluate reads.
  const ColumnSet& needs() const { return m_needs; }

  // How the patterns on the message were answered by evaluate so far: by their
  // plans, or by the engine.
  const MessageStats& messageStats() const { return m_messageStats; }

  // The same for the patterns on the whole row, which are answered from the
  // dictionaries and the messages, without building rows.
  const MessageStats& rowStats() const { return m_rowStats; }

  // How many blocks evaluate found, from the columns and the plans alone, to
  // have no line that the filters let through, and so looked at no line of.
  uint64_t rejectedBlocks() const { return m_rejectedBlocks; }

 private:
  // The fields a pattern can be on: pid, tid, tag, message and the whole row
  // as shown.
  static constexpr size_t FIELD_COUNT = 5U;
  template <class Value>
  using PerField = std::array<Value, FIELD_COUNT>;

  // A filter's predicate, its patterns held by the matchers.
  struct Rule {
    FilterId id = 0U;
    LevelMask levels = 0U;
    std::optional<TimeLimits> time;
    // Where each pattern is in the matcher of its field.
    PerField<std::optional<size_t>> patterns;
  };

  // The patterns of some rules, and which of them were last found.
  struct Matchers {
    std::vector<TextMatcher> fields;  // one per field
    PerField<std::vector<uint8_t>> found;
  };

  // The search of one line. A field is searched when a rule first needs it,
  // and the row as shown is built then.
  struct LineSearch {
    const LogLine& line;
    Matchers& matchers;
    std::string& row;
    bool rowBuilt = false;
    PerField<bool> searched{};
  };

  // Gathers the patterns of rules before they are compiled.
  struct Patterns {
    PerField<std::vector<TextMatch>> matches;
    // Who each one came from.
    PerField<std::vector<FilterId>> owners;
  };

  // What a line asks of a block's columns: its numbers, and the text of the
  // fields that are not numbers, found when first wanted.
  struct ColumnSearch {
    const ColumnSource& block;
    size_t line = 0U;
    uint8_t level = 0U;
    std::string& row;
    Matchers& matchers;
    std::array<char, CLOCK_TEXT_SIZE> clock{};
    bool rowBuilt = false;
    PerField<bool> searched{};
  };

  // For the PID, TID and tag of a block, what each text of its dictionary is
  // asked once: whether any plain negative or positive pattern is found in it,
  // and which of the shown patterns are.
  struct Tables {
    std::array<std::vector<uint8_t>, COLUMN_FIELD_MAX> plainNegative;
    std::array<std::vector<uint8_t>, COLUMN_FIELD_MAX> plainPositive;
    std::array<std::vector<uint8_t>, COLUMN_FIELD_MAX> shown;  // entry, pattern
    std::array<size_t, COLUMN_FIELD_MAX> shownCount{};
  };

  FilterEvaluator(Matchers i_plainNegatives, Matchers i_plainPositives,
                  Matchers i_shown);

  void buildTables(const ColumnSource& i_block);
  // Whether the positive filters may match some line of the block: false means
  // none can, and no line passes. With i_tables false the fields that have a
  // dictionary are taken to be possible, as their tables are not made yet.
  bool anyLinePossible(bool i_tables) const;
  bool columnVisible(
      ColumnSearch& o_search,
      const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers);
  bool columnMatches(
      const Rule& i_rule, ColumnSearch& o_search,
      const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers);
  bool columnAnyFound(
      const Matchers& i_matchers, const MessagePatterns& i_message,
      const RowPatterns& i_row,
      const std::array<std::vector<uint8_t>, COLUMN_FIELD_MAX>& i_tables,
      ColumnSearch& o_search,
      const std::array<std::span<const uint32_t>, COLUMN_FIELD_MAX>& i_numbers);
  static bool isInTime(const TimeLimits& i_limits, const LogLine& i_line);
  // The text of the message, or the row as shown, of the line searched.
  static std::string_view columnText(size_t i_field, ColumnSearch& o_search);

  static Rule addRule(const Predicate& i_predicate, const FilterId i_id,
                      Patterns& o_patterns);
  static std::expected<Matchers, FilterError> compile(
      const Patterns& i_patterns);
  static bool matches(const Rule& i_rule, LineSearch& o_search);
  static bool anyMatches(const std::span<const Rule> i_rules,
                         LineSearch& o_search);
  // Whether a predicate is one pattern, and nothing else.
  static bool isPlain(const Predicate& i_predicate);
  // Whether any pattern is found in the line, of plain filters.
  static bool anyFound(const Matchers& i_matchers, LineSearch& o_search);
  // A field's text, the row as shown built if it is that one.
  static std::string_view textOf(size_t i_field, LineSearch& o_search);

  // For isVisible: the plain filters, and all the others.
  Matchers m_plainNegatives;
  Matchers m_plainPositives;
  Matchers m_shown;
  std::vector<Rule> m_negatives;
  std::vector<Rule> m_positives;
  bool m_hasPositives = false;  // plain or not
  std::string m_row;            // the row as shown, kept to not allocate
  ColumnSet m_needs;            // what evaluate reads of a block
  bool m_needsRows = false;     // a pattern is on the whole row
  Tables m_tables;              // of the block last evaluated
  // The patterns on the message of each group, answered by their plans where
  // they can be, for the block last evaluated.
  MessagePatterns m_messagePlainNegatives;
  MessagePatterns m_messagePlainPositives;
  MessagePatterns m_messageShown;
  MessageStats m_messageStats;
  // The same for the patterns on the whole row.
  RowPatterns m_rowPlainNegatives;
  RowPatterns m_rowPlainPositives;
  RowPatterns m_rowShown;
  MessageStats m_rowStats;
  uint64_t m_rejectedBlocks = 0U;
};

}  // namespace iv::logcat
