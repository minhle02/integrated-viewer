#include <catch2/catch_test_macros.hpp>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/adb/FeatureList.h"

namespace iv::adb {
namespace {

// An answer with its length in hex.
std::string counted(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

}  // namespace

TEST_CASE("FeatureList: a whole answer gives the names of the features") {
  CHECK(FeatureList::parse(counted("shell_v2,cmd,abb_exec")) ==
        std::vector<std::string>{"shell_v2", "cmd", "abb_exec"});
}

TEST_CASE("FeatureList: one feature is a list of one") {
  CHECK(FeatureList::parse(counted("cmd")) == std::vector<std::string>{"cmd"});
}

TEST_CASE("FeatureList: spaces are cut and empty names are skipped") {
  CHECK(FeatureList::parse(counted(" shell_v2 ,, cmd ,\r\n")) ==
        std::vector<std::string>{"shell_v2", "cmd"});
}

TEST_CASE("FeatureList: an answer of no bytes is an empty list") {
  CHECK(FeatureList::parse("0000") == std::vector<std::string>{});
}

TEST_CASE("FeatureList: an answer of only commas is an empty list") {
  CHECK(FeatureList::parse(counted(",,")) == std::vector<std::string>{});
}

TEST_CASE("FeatureList: an answer that is not whole gives nothing yet") {
  CHECK_FALSE(FeatureList::parse("").has_value());
  CHECK_FALSE(FeatureList::parse("00").has_value());
  // The length says 16 bytes, and 5 came.
  CHECK_FALSE(FeatureList::parse("0010shell").has_value());
  const std::string whole = counted("shell_v2,cmd");
  CHECK_FALSE(
      FeatureList::parse(whole.substr(0U, whole.size() - 1U)).has_value());
  CHECK(FeatureList::parse(whole).has_value());
}

TEST_CASE("FeatureList: a length that is not hex gives nothing") {
  CHECK_FALSE(FeatureList::parse("zzzzshell_v2").has_value());
}

TEST_CASE("FeatureList: bytes after the answer are not part of it") {
  CHECK(FeatureList::parse(counted("cmd") + "extra,bytes") ==
        std::vector<std::string>{"cmd"});
}

TEST_CASE("FeatureList: the name of shell protocol 2") {
  CHECK(FeatureList::SHELL_V2 == "shell_v2");
}

}  // namespace iv::adb
