// Times the literal matcher against RE2 on the messages of a log: a prototype
// measurement, not product code.
//
//   iv_literal_proto <a .log file> [repeats]
//
// The messages of the lines, joined by '\n', are searched on one thread, as a
// block's messages are: for the lines that hold the pattern, and for whether a
// block of 1 MB holds it at all.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <iterator>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/LiteralMatcher.h"
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/PatternPlan.h"
#include "iv/logcat/core/TextMatcher.h"

namespace {

using iv::logcat::LiteralMatcher;
using iv::logcat::LogLine;
using iv::logcat::LogLineParser;
using iv::logcat::PatternPlan;
using iv::logcat::PLAN_LITERALS;
using iv::logcat::PlanLiteral;
using iv::logcat::TextMatch;
using iv::logcat::TextMatcher;
using Clock = std::chrono::steady_clock;

constexpr size_t CHUNK = size_t{1} << 20U;

template <class Work>
double best(const int i_repeats, Work&& i_work) {
  double fastest = 1e9;
  for (int repeat = 0; repeat < i_repeats; ++repeat) {
    const auto start = Clock::now();
    i_work();
    fastest = std::min(
        fastest, std::chrono::duration<double>(Clock::now() - start).count());
  }
  return fastest;
}

}  // namespace

int runMain(int i_count, char** i_arguments) {
  if (i_count < 2) {
    std::println(stderr, "usage: iv_literal_proto <file.log> [repeats]");
    return 2;
  }
  const int repeats =
      i_count > 2 ? static_cast<int>(std::strtol(i_arguments[2], nullptr, 10))
                  : 5;
  std::ifstream file(i_arguments[1], std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());

  // The messages, one to a line, and where the lines are.
  std::string messages;
  std::vector<size_t> starts;
  std::string_view rest = text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const LogLine line = LogLineParser::read(rest.substr(0U, end));
    starts.push_back(messages.size());
    messages += line.message;
    messages += '\n';
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1U);
  }
  const size_t lines = starts.size();
  std::println("{}: {} lines, {:.1f} MB of messages", i_arguments[1], lines,
               static_cast<double>(messages.size()) / 1e6);
  const double megabytes = static_cast<double>(messages.size()) / 1e9;

  // The chunks of about 1 MB, each ending at a newline.
  std::vector<std::string_view> chunks;
  for (size_t at = 0U; at < messages.size();) {
    size_t end = std::min(at + CHUNK, messages.size());
    if (end < messages.size()) {
      end = messages.find('\n', end);
      end = end == std::string::npos ? messages.size() : end + 1U;
    }
    chunks.emplace_back(messages.data() + at, end - at);
    at = end;
  }

  const std::vector<TextMatch> patterns = {
      {"timeout", false},
      {"zzzzqq", false},
      {"#a1f", false},
      {"Activity", false},
      {"activity", true},
      {"(?i)activity|error", false},
      {"\\bgoogle\\b", false},
      {"a", false},
      {"timeout|connect|wifi|bluetooth|socket", false}};
  for (const TextMatch& pattern : patterns) {
    const PatternPlan plan = PatternPlan::of(pattern);
    if (plan.kind() != PLAN_LITERALS) {
      std::println("{}: not a literal pattern", pattern.pattern);
      continue;
    }
    const std::vector<PlanLiteral> literals(plan.literals().begin(),
                                            plan.literals().end());
    const LiteralMatcher matcher(literals);
    auto engine = TextMatcher::create(std::span(&pattern, 1U));
    if (!engine) {
      return 1;
    }

    // The lines that hold the pattern.
    size_t byLiteral = 0U;
    const double literalLines = best(repeats, [&] {
      byLiteral = 0U;
      LiteralMatcher::Scan scan = matcher.scan(messages);
      while (const auto hit = scan.next()) {
        ++byLiteral;
        const size_t end = messages.find('\n', hit->begin);
        scan.skipTo(end + 1U);
      }
    });
    size_t byEngine = 0U;
    const double engineLines = best(repeats, [&] {
      byEngine = 0U;
      for (size_t line = 0U; line < lines; ++line) {
        const size_t end =
            line + 1U < lines ? starts[line + 1U] - 1U : messages.size() - 1U;
        byEngine += engine->matchesAny(std::string_view(
                        messages.data() + starts[line], end - starts[line]))
                        ? 1U
                        : 0U;
      }
    });

    // Whether a block of 1 MB holds it at all.
    size_t chunksByLiteral = 0U;
    const double literalChunks = best(repeats, [&] {
      chunksByLiteral = 0U;
      for (const std::string_view chunk : chunks) {
        chunksByLiteral += matcher.contains(chunk) ? 1U : 0U;
      }
    });
    size_t chunksByEngine = 0U;
    const double engineChunks = best(repeats, [&] {
      chunksByEngine = 0U;
      for (const std::string_view chunk : chunks) {
        chunksByEngine += engine->matchesAny(chunk) ? 1U : 0U;
      }
    });

    std::println(
        "{:38s} lines {:>8}{} | per line: literal {:6.2f} GB/s, RE2 {:5.2f} "
        "GB/s ({:4.1f}x) | whole block: literal {:6.2f} GB/s, RE2 {:5.2f} GB/s "
        "({:4.1f}x){}",
        pattern.pattern + (pattern.ignoreCase ? " (ignore case)" : ""),
        byLiteral, byLiteral == byEngine ? "" : " DIFFERENT",
        megabytes / literalLines, megabytes / engineLines,
        engineLines / literalLines, megabytes / literalChunks,
        megabytes / engineChunks, engineChunks / literalChunks,
        chunksByLiteral == chunksByEngine ? "" : " DIFFERENT");
  }
  return 0;
}

int main(const int i_count, char** const i_arguments) {
  try {
    return runMain(i_count, i_arguments);
  } catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
  } catch (...) {
    std::fputs("unknown error", stderr);
  }
  return EXIT_FAILURE;
}
