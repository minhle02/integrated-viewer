#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

#include "iv/kvstorage/DocumentCodec.h"

namespace iv::kvstorage {
namespace {

constexpr std::string_view TEXT = R"(format = 1
quick-groups = []

[versions]
quick-groups = 2
filter-sets = 3

[[filter-sets]]
name = 'Car boot'
on = false

[[filter-sets.filters]]
kind = 'positive'
name = 'Zygote'
tag = '^Zygote$'

[[filter-sets.filters]]
kind = 'negative'
name = 'noise'

[[filter-sets]]
name = 'Empty'
on = true

[settings.'logcat.view']
version = 1
pageMaxLines = 3

[settings.'plugins.list']
off = [ 'one', 'two' ]
)";

}  // namespace

TEST_CASE("Document: a text goes to a document and back") {
  const auto document = DocumentCodec::parse(TEXT);
  REQUIRE(document.has_value());
  REQUIRE(document->lists.size() == 2U);
  CHECK(document->lists[0].id == "quick-groups");
  CHECK(document->lists[0].items.empty());
  CHECK(document->lists[0].version == 2);
  const ItemList& sets = document->lists[1];
  CHECK(sets.id == "filter-sets");
  CHECK(sets.version == 3);
  REQUIRE(sets.items.size() == 2U);
  CHECK(sets.items[0].rowsKey == "filters");
  CHECK(sets.items[0].rows.size() == 2U);
  CHECK(sets.items[1].rows.empty());
  REQUIRE(document->settings.size() == 2U);
  CHECK(document->settings[0].section == "logcat.view");
  CHECK(document->settings[0].values.version() == 1);
  CHECK(document->settings[1].values.version() == 0);
  CHECK(DocumentCodec::print(*document) == TEXT);
}

TEST_CASE("Document: an error gives the line") {
  const auto document = DocumentCodec::parse("format = 1\n[[filter-sets]\n");
  REQUIRE_FALSE(document.has_value());
  CHECK(document.error().message.starts_with("line 2"));
}

TEST_CASE("Document: a text that is no configuration file is refused") {
  CHECK_FALSE(DocumentCodec::parse("").has_value());
  CHECK_FALSE(DocumentCodec::parse("name = 'a'\n").has_value());
  CHECK_FALSE(DocumentCodec::parse("format = 2\n").has_value());
  CHECK_FALSE(DocumentCodec::parse("format = 1\n" +
                                   std::string(DocumentCodec::MOST_BYTES, '#'))
                  .has_value());
}

TEST_CASE("Document: what it cannot hold is left out") {
  const auto document = DocumentCodec::parse(
      "format = 1\nother = 5\n[[list]]\nname = 'a'\nwhen = 1979-05-27\n"
      "[settings.'ui.theme']\ntheme = 'dark'\nsince = 1979-05-27\n");
  REQUIRE(document.has_value());
  REQUIRE(document->lists.size() == 1U);
  CHECK(document->lists[0].version == 0);
  CHECK(document->lists[0].items[0].fields.fields().size() == 1U);
  REQUIRE(document->settings.size() == 1U);
  CHECK(document->settings[0].values.entries().size() == 1U);
}

}  // namespace iv::kvstorage
