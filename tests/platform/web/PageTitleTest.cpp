// PageTitle over the globals of the page: globalThis is the page's window here.

#include <emscripten/emscripten.h>

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>

#include "iv/platform/PageTitle.h"

namespace iv::platform {
namespace {

// The globals that the site would set, taken away at the end of the test.
class SiteGlobals {
 public:
  explicit SiteGlobals(const char* const i_script) {
    emscripten_run_script(i_script);
  }
  SiteGlobals(const SiteGlobals&) = delete;
  SiteGlobals& operator=(const SiteGlobals&) = delete;
  ~SiteGlobals() {
    emscripten_run_script(
        "delete globalThis.ivTitle;"
        "if (globalThis.ivRemote) delete globalThis.ivRemote.title;");
  }
};

}  // namespace

TEST_CASE("PageTitle: a page with neither global has no title") {
  const SiteGlobals none("");
  CHECK_FALSE(PageTitle::read().has_value());
}

TEST_CASE("PageTitle: window.ivTitle gives the title") {
  const SiteGlobals site("globalThis.ivTitle = 'AAOS-48213 \\u00b7 cluster';");
  CHECK(PageTitle::read() ==
        std::optional<std::string>("AAOS-48213 \xc2\xb7 cluster"));
}

TEST_CASE("PageTitle: ivRemote.title comes before ivTitle") {
  const SiteGlobals site(
      "globalThis.ivRemote = globalThis.ivRemote || {};"
      "globalThis.ivRemote.title = 'remote'; globalThis.ivTitle = 'plain';");
  CHECK(PageTitle::read() == std::optional<std::string>("remote"));
}

TEST_CASE("PageTitle: a value that is not a string is not a title") {
  const SiteGlobals site(
      "globalThis.ivRemote = globalThis.ivRemote || {};"
      "globalThis.ivRemote.title = 42; globalThis.ivTitle = {};");
  CHECK_FALSE(PageTitle::read().has_value());
}

}  // namespace iv::platform
