#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "iv/kvstorage/TomlCodec.h"

namespace iv::kvstorage {
namespace {

Section sectionOf(const std::string_view i_text) {
  auto parsed = TomlCodec::parse(i_text);
  REQUIRE(parsed.has_value());
  return std::move(*parsed);
}

// Writes the value, reads it back, and gives what was read.
Value roundTrip(const Value& i_value) {
  Section section;
  section.set("key", i_value);
  const Section back = sectionOf(TomlCodec::print(section));
  REQUIRE(back.entries().size() == 1U);
  REQUIRE(back.find("key") != nullptr);
  return *back.find("key");
}

TEST_CASE("TomlCodec: each type of value goes to text and back unchanged") {
  CHECK(roundTrip(true) == Value{true});
  CHECK(roundTrip(false) == Value{false});
  CHECK(roundTrip(int64_t{0}) == Value{int64_t{0}});
  CHECK(roundTrip(int64_t{-42}) == Value{int64_t{-42}});
  CHECK(roundTrip(std::numeric_limits<int64_t>::max()) ==
        Value{std::numeric_limits<int64_t>::max()});
  CHECK(roundTrip(std::numeric_limits<int64_t>::min()) ==
        Value{std::numeric_limits<int64_t>::min()});
  CHECK(roundTrip(1.5) == Value{1.5});
  CHECK(roundTrip(0.1) == Value{0.1});
  CHECK(roundTrip(1e300) == Value{1e300});
  CHECK(roundTrip(-0.0) == Value{-0.0});
  CHECK(roundTrip(std::string("text")) == Value{std::string("text")});
  CHECK(roundTrip(std::string()) == Value{std::string()});
  CHECK(roundTrip(List{}) == Value{List{}});
  const List list{int64_t{1}, std::string("a"), true, 2.5};
  CHECK(roundTrip(list) == Value{list});
}

TEST_CASE("TomlCodec: a float that is not a number goes back") {
  const Value infinite = roundTrip(std::numeric_limits<double>::infinity());
  REQUIRE(std::holds_alternative<double>(infinite));
  CHECK(std::isinf(std::get<double>(infinite)));
  const Value none = roundTrip(std::numeric_limits<double>::quiet_NaN());
  REQUIRE(std::holds_alternative<double>(none));
  CHECK(std::isnan(std::get<double>(none)));
}

TEST_CASE("TomlCodec: strings with odd characters go back unchanged") {
  for (const std::string& text :
       {std::string("it's"), std::string("a\nb"), std::string("a\r\nb"),
        std::string("tab\there"), std::string("\"quoted\""),
        std::string("back\\slash"), std::string("it's a\nmulti 'line'"),
        std::string("\x01\x02 control"), std::string("ends with '"),
        std::string("日本語 ✓"), std::string("'''"), std::string(" "),
        std::string("\r"), std::string("a\n")}) {
    CAPTURE(text);
    CHECK(roundTrip(text) == Value{text});
  }
}

TEST_CASE("TomlCodec: a regular expression is a literal string") {
  Section section;
  section.set("include", std::string(R"X(\d+\s"(\w+)")X"));
  CHECK(TomlCodec::print(section) == "include = '\\d+\\s\"(\\w+)\"'\n");
}

TEST_CASE("TomlCodec: text with a quote and no line break is a basic string") {
  Section section;
  section.set("exclude", std::string("it's a 'quoted' tag"));
  CHECK(TomlCodec::print(section) == "exclude = \"it's a 'quoted' tag\"\n");
}

TEST_CASE("TomlCodec: text with a line break is a multi-line literal string") {
  Section section;
  section.set("note", std::string("one 'a'\ntwo"));
  const std::string text = TomlCodec::print(section);
  CHECK(text.starts_with("note = '''"));
  CHECK(sectionOf(text).find("note") != nullptr);
}

TEST_CASE("TomlCodec: the version is the first line, and not a key") {
  Section section;
  section.set("a", int64_t{1});
  section.setVersion(3);
  CHECK(TomlCodec::print(section) == "version = 3\na = 1\n");
  const Section back = sectionOf("a = 1\nversion = 3\n");
  CHECK(back.version() == 3);
  CHECK(back.find("version") == nullptr);
  CHECK(back.entries().size() == 1U);
}

TEST_CASE("TomlCodec: no version is version 0, and is not written") {
  Section section;
  section.set("a", true);
  CHECK(TomlCodec::print(section) == "a = true\n");
  CHECK(sectionOf("a = true\n").version() == 0);
}

TEST_CASE("TomlCodec: the keys keep the order of the text") {
  const Section section = sectionOf("zeta = 1\nalpha = 2\nmid = 3\n");
  REQUIRE(section.entries().size() == 3U);
  CHECK(section.entries()[0].key == "zeta");
  CHECK(section.entries()[1].key == "alpha");
  CHECK(section.entries()[2].key == "mid");
  CHECK(TomlCodec::print(section) == "zeta = 1\nalpha = 2\nmid = 3\n");
}

TEST_CASE("TomlCodec: comments are read past and are not written") {
  const Section section = sectionOf("# top\na = 1 # side\n");
  CHECK(TomlCodec::print(section) == "a = 1\n");
}

TEST_CASE("TomlCodec: a date stays as it was") {
  const Section section = sectionOf("when = 2024-01-02\nat = 10:20:30\n");
  CHECK(section.find("when") == nullptr);
  REQUIRE(section.entries().size() == 2U);
  CHECK(section.entries()[0].raw == "2024-01-02");
  CHECK(TomlCodec::print(section) == "when = 2024-01-02\nat = 10:20:30\n");
}

TEST_CASE("TomlCodec: a table and a list of tables stay as they were") {
  const Section section = sectionOf(
      "keep = [{ a = [1] }, { b = 2 }]\n"
      "[sub]\n"
      "x = 1\n"
      "[sub.deep]\n"
      "y = 'z'\n");
  CHECK(section.find("sub") == nullptr);
  const std::string text = TomlCodec::print(section);
  const Section again = sectionOf(text);
  CHECK(TomlCodec::print(again) == text);
  CHECK(again.entries().size() == 2U);
  CHECK(text.find("keep = [ { a = [ 1 ] }, { b = 2 } ]") != std::string::npos);
  CHECK(text.find("sub = { deep = { y = 'z' }, x = 1 }") != std::string::npos);
}

TEST_CASE("TomlCodec: records go to [[key]] blocks and back unchanged") {
  Section section;
  section.setVersion(1);
  const Records records{
      Record{{{"kind", std::string("negative")},
              {"name", std::string("noise")},
              {"enabled", false}}},
      Record{{{"kind", std::string("color")},
              {"color", int64_t{3}},
              {"message", std::string(R"X(\bFATAL\b|"crash")X")},
              {"scale", 1.5}}},
      Record{}};
  section.set("filters", records);
  section.set("after", int64_t{7});
  const std::string text = TomlCodec::print(section);
  // The plain keys come first, the blocks last.
  CHECK(text.starts_with(
      "version = 1\nafter = 7\n\n[[filters]]\nkind = 'negative'\n"));
  CHECK(text.find("message = '\\bFATAL\\b|\"crash\"'") != std::string::npos);
  const Section back = sectionOf(text);
  REQUIRE(back.find("filters") != nullptr);
  CHECK(*back.find("filters") == Value{records});
  CHECK(*back.find("after") == Value{int64_t{7}});
  CHECK(TomlCodec::print(back) == text);
}

TEST_CASE("TomlCodec: the fields of a record keep the order of the text") {
  const Section section = sectionOf(
      "[[items]]\nzeta = 1\nalpha = 'a'\nmid = true\n[[items]]\nb = 2\n");
  const Value* const value = section.find("items");
  REQUIRE(value != nullptr);
  const Records& records = std::get<Records>(*value);
  REQUIRE(records.size() == 2U);
  REQUIRE(records[0].fields().size() == 3U);
  CHECK(records[0].fields()[0].first == "zeta");
  CHECK(records[0].fields()[1].first == "alpha");
  CHECK(records[0].fields()[2].first == "mid");
  REQUIRE(records[0].find("alpha") != nullptr);
  CHECK(*records[0].find("alpha") == Scalar{std::string("a")});
  CHECK(records[0].find("none") == nullptr);
}

TEST_CASE("TomlCodec: an empty list of records is an empty list") {
  Section section;
  section.set("filters", Records{});
  const std::string text = TomlCodec::print(section);
  CHECK(text == "filters = []\n");
  CHECK(*sectionOf(text).find("filters") == Value{List{}});
}

TEST_CASE("TomlCodec: tables with a list in them stay as text") {
  const Section section =
      sectionOf("[[items]]\nlist = [1, 2]\n[[items]]\nb = 1\n");
  CHECK(section.find("items") == nullptr);
  const std::string text = TomlCodec::print(section);
  CHECK(text.find("items = [ { list = [ 1, 2 ] }, { b = 1 } ]") !=
        std::string::npos);
  CHECK(sectionOf(text).entries().size() == 1U);
}

TEST_CASE("TomlCodec: a list that holds a list stays as it was") {
  const Section section = sectionOf("nested = [[1, 2], [3]]\n");
  CHECK(section.find("nested") == nullptr);
  CHECK(TomlCodec::print(section) == "nested = [ [ 1, 2 ], [ 3 ] ]\n");
}

TEST_CASE("TomlCodec: a mixed list is a list of scalars") {
  const Section section = sectionOf("mixed = [1, 'a', true]\n");
  const Value* const value = section.find("mixed");
  REQUIRE(value != nullptr);
  CHECK(*value == Value{List{int64_t{1}, std::string("a"), true}});
}

TEST_CASE("TomlCodec: a key that needs quotes is written with them") {
  const Section section = sectionOf("\"a b\" = 1\n\"it's\" = 2\n");
  const std::string text = TomlCodec::print(section);
  CHECK(text == "'a b' = 1\n\"it's\" = 2\n");
  const Section again = sectionOf(text);
  CHECK(again.find("a b") != nullptr);
  CHECK(again.find("it's") != nullptr);
}

TEST_CASE("TomlCodec: a version that is not a number is dropped") {
  const Section section = sectionOf("version = 'x'\na = 1\n");
  CHECK(section.version() == 0);
  CHECK(section.entries().size() == 1U);
}

TEST_CASE("TomlCodec: bad text gives an error that says where") {
  const auto result = TomlCodec::parse("a = 1\nb = = 2\n");
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(result.error().message.starts_with("line 2"));
  CHECK_FALSE(TomlCodec::parse("a = 1\na = 2\n").has_value());
  CHECK_FALSE(TomlCodec::parse("[unclosed\n").has_value());
}

TEST_CASE("TomlCodec: empty text is an empty section") {
  const Section section = sectionOf("");
  CHECK(section.entries().empty());
  CHECK(TomlCodec::print(section).empty());
}

}  // namespace
}  // namespace iv::kvstorage
