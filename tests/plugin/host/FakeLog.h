#pragma once

// A log of a few lines, as the window gives it to its plugins.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::plugin::test {

class FakeLog final : public LogAccess {
 public:
  // A line of a new load, or of the same one.
  void add(const int64_t i_pid, const int64_t i_tid, const std::string& i_tag,
           const std::string& i_message) {
    lines.push_back({.time = "12-29 10:00:00.000",
                     .pid = i_pid,
                     .tid = i_tid,
                     .level = "I",
                     .tag = i_tag,
                     .message = i_message,
                     .text = i_tag + ": " + i_message});
  }

  std::expected<uint64_t, LogScanFailure> count(
      const LogIdKind i_kind) override {
    return ask(i_kind);
  }
  std::expected<uint64_t, LogScanFailure> find(const LogFind& i_find) override {
    return ask(i_find);
  }
  void forget(const uint64_t i_ticket) override {
    forgotten.push_back(i_ticket);
    waiting.erase(i_ticket);
  }
  LogMark mark() const override { return {run, lines.size()}; }
  QuickTexts quickFilter() const override { return quick; }
  void setQuickFilter(const QuickTexts& i_texts) override {
    for (size_t slot = 0U; slot < QUICK_SLOT_MAX; ++slot) {
      if (i_texts.at(slot)) {
        quick.at(slot) = i_texts.at(slot);
      }
    }
  }

  // Answers each scan that waits, from the lines there are now.
  void answer(PluginHost& o_host) {
    for (const auto& [ticket, scan] : std::exchange(waiting, {})) {
      LogScanDone done{
          .ticket = ticket, .mark = mark(), .cut = cut, .result = {}};
      if (failure) {
        done.result = *failure;
      } else if (const auto* const kind = std::get_if<LogIdKind>(&scan)) {
        done.result = counts(*kind);
      } else {
        done.result = found(std::get<LogFind>(scan));
      }
      o_host.finishScan(std::move(done));
    }
  }

  using Asked = std::variant<LogIdKind, LogFind>;
  std::vector<LogFoundLine> lines;
  uint64_t run = 1U;
  bool cut = false;
  // What each scan gets, in place of an answer.
  std::optional<LogScanFailure> failure;
  // Why no scan starts.
  std::optional<LogScanFailure> refusal;
  // The counts that each scan gets, in place of those of the lines.
  std::optional<std::vector<LogTagCount>> tagCounts;
  QuickTexts quick;
  std::map<uint64_t, Asked> waiting;
  std::vector<Asked> asked;
  std::vector<uint64_t> forgotten;

 private:
  std::expected<uint64_t, LogScanFailure> ask(Asked i_asked) {
    if (refusal) {
      return std::unexpected(*refusal);
    }
    asked.push_back(i_asked);
    waiting.emplace(++m_last, std::move(i_asked));
    return m_last;
  }

  std::vector<LogTagCount> counts(const LogIdKind i_kind) const {
    if (tagCounts) {
      return *tagCounts;
    }
    std::map<std::string, std::map<uint32_t, uint64_t>> tags;
    for (const LogFoundLine& line : lines) {
      const auto& id = i_kind == LOG_ID_KIND_PID ? line.pid : line.tid;
      ++tags[line.tag][static_cast<uint32_t>(id.value_or(0))];
    }
    std::vector<LogTagCount> made;
    for (const auto& [tag, ids] : tags) {
      LogTagCount count{.tag = tag, .lines = 0U, .ids = {}, .idLines = {}};
      std::vector<std::pair<uint32_t, uint64_t>> sorted(ids.begin(), ids.end());
      std::ranges::stable_sort(sorted, std::greater{},
                               &std::pair<uint32_t, uint64_t>::second);
      for (const auto& [id, idLines] : sorted) {
        count.lines += idLines;
        count.ids.push_back(id);
        count.idLines.push_back(idLines);
      }
      made.push_back(std::move(count));
    }
    std::ranges::stable_sort(made, std::greater{}, &LogTagCount::lines);
    return made;
  }

  std::vector<LogFoundLine> found(const LogFind& i_find) const {
    std::vector<LogFoundLine> made;
    const auto compiled = [](const std::optional<LogPattern>& i_pattern) {
      return std::regex(i_pattern ? i_pattern->pattern : std::string());
    };
    const std::regex tag = compiled(i_find.patterns[QUICK_SLOT_TAG]);
    const std::regex message = compiled(i_find.patterns[QUICK_SLOT_MESSAGE]);
    for (const LogFoundLine& line : lines) {
      if (made.size() < i_find.limit && std::regex_search(line.tag, tag) &&
          std::regex_search(line.message, message)) {
        made.push_back(line);
      }
    }
    return made;
  }

  uint64_t m_last = 0U;
};

}  // namespace iv::plugin::test
