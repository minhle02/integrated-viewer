#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "MemoryKvBackend.h"
#include "MirrorSourceChoice.h"
#include "iv/kvstorage/Store.h"
#include "iv/options/OptionCatalog.h"

namespace iv::apps {
namespace {

using Choice = MirrorSourceChoice;

TEST_CASE("MirrorSourceChoice: a site with no mirror leaves no choice") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  const Choice choice(&store, std::nullopt, [] {});
  CHECK(choice.value() == Choice::BUILT_IN);
  CHECK_FALSE(choice.isOffered());
}

TEST_CASE("MirrorSourceChoice: the default is that of the site") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  CHECK(Choice(&store, SiteMirror{.title = "Lab"}, [] {}).value() ==
        Choice::BUILT_IN);
  CHECK(Choice(&store, SiteMirror{.title = "Lab", .isDefault = true}, [] {
        }).value() == Choice::SITE);
}

TEST_CASE("MirrorSourceChoice: what the user picks wins over the default") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  const SiteMirror first{.title = "Lab", .isDefault = true};
  uint32_t changes = 0U;
  Choice choice(&store, first, [&changes] { ++changes; });

  choice.pick(std::string(Choice::BUILT_IN));
  CHECK(choice.value() == Choice::BUILT_IN);
  CHECK(changes == 1U);
  // Also at the next start.
  CHECK(Choice(&store, first, [] {}).value() == Choice::BUILT_IN);

  // A pick of the default is a pick too: the site can change its default.
  choice.pick(std::string(Choice::SITE));
  CHECK(changes == 2U);
  CHECK(Choice(&store, SiteMirror{.title = "Lab"}, [] {}).value() ==
        Choice::SITE);

  // The same source again is no change, and neither is an unknown one.
  choice.pick(std::string(Choice::SITE));
  choice.pick("lab/far");
  CHECK(choice.value() == Choice::SITE);
  CHECK(changes == 2U);

  // A reset gives the default back.
  choice.pick(std::string(Choice::BUILT_IN));
  choice.pick(std::nullopt);
  CHECK(choice.value() == Choice::SITE);
  CHECK(Choice(&store, SiteMirror{.title = "Lab"}, [] {}).value() ==
        Choice::BUILT_IN);
}

TEST_CASE("MirrorSourceChoice: a picked source that is gone stays picked") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  Choice(&store, SiteMirror{.title = "Lab"}, [] {
  }).pick(std::string(Choice::SITE));

  Choice choice(&store, std::nullopt, [] {});
  CHECK(choice.usesShared());
  REQUIRE(choice.isOffered());
  CHECK(choice.entry().spec.choices.at(1).label == "Shared mirror (missing)");
}

TEST_CASE("MirrorSourceChoice: the option reads and writes the source") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  Choice choice(&store, SiteMirror{.title = "Lab mirror"}, [] {});
  options::OptionCatalog catalog;
  catalog.setParts({{.id = "connection",
                     .title = "Connection",
                     .entries = {choice.entry()}}});
  const options::OptionId id{"connection", std::string(Choice::KEY)};
  CHECK(catalog.find(id)->spec.choices.at(1).label == "Lab mirror");

  REQUIRE(catalog.write(id, std::string(Choice::SITE)).has_value());
  CHECK(choice.usesShared());
  CHECK_FALSE(catalog.write(id, std::string("lab/far")).has_value());

  catalog.reset(id);
  CHECK_FALSE(choice.usesShared());
}

TEST_CASE("MirrorSourceChoice: on desktop, the plugins offer the sources") {
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  std::vector<PluginMirror> offered;
  uint32_t changes = 0U;
  Choice choice(
      &store, [&offered] { return offered; }, [&changes] { ++changes; });
  CHECK_FALSE(choice.isOffered());
  CHECK(choice.value() == Choice::BUILT_IN);

  offered = {{.value = "lab/far", .title = "Lab mirror"}};
  REQUIRE(choice.isOffered());
  CHECK(choice.entry().spec.choices.at(1).label == "Lab mirror");
  choice.pick(std::string(Choice::SITE));  // only on the web
  CHECK(changes == 0U);
  choice.pick("lab/far");
  CHECK(changes == 1U);
  CHECK(choice.usesShared());

  // It stays picked when its plugin is gone.
  offered.clear();
  REQUIRE(choice.entry().spec.choices.size() == 2U);
  CHECK(choice.entry().spec.choices.at(1).label == "lab/far (missing)");
  choice.pick(std::nullopt);
  CHECK_FALSE(choice.isOffered());
}

}  // namespace
}  // namespace iv::apps
