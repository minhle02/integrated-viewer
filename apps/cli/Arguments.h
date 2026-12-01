#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/Request.h"

namespace iv::cli {

// What the command line asks for.
struct Options {
  std::optional<logcat::FilterSet> filters;  // if any filter was given
  std::optional<logcat::TextMatch> search;   // what to look for after it
  // Rows to print: of the search results if there is a search, else of the log.
  std::optional<logcat::FetchRows> rows;
  std::vector<std::filesystem::path> paths;
};

// A condition option and its value, such as "--tag" and "Net".
struct ConditionOption {
  std::string_view name;
  std::string_view value;
};

// Reads the command line.
class Arguments {
 public:
  static const char* usage();

  // The arguments after the program's name, or nothing if they are not right.
  // Filters get the ids 1, 2, ... in the order given.
  static std::optional<Options> parse(std::span<const char* const> i_arguments);

 private:
  // Adds one condition. False if the name or the value is not right, or the
  // condition was already given.
  static bool addCondition(logcat::Predicate& o_predicate,
                           const ConditionOption& i_option);
};

}  // namespace iv::cli
