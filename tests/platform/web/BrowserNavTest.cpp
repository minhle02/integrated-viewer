// BrowserNav over the real apps/integrated-web/NavButtons.js, which the test
// links as a pre-js: the page's window.ivNav is globalThis.ivNav here.

#include <emscripten/emscripten.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <string>

#include "iv/platform/BrowserNav.h"

namespace iv::platform {
namespace {

// Runs a script on the main thread, and gives its number.
int run(const std::string& i_script) {
  return emscripten_run_script_int(i_script.c_str());
}

// A button of the site that counts its clicks in globalThis.clicks[name], and
// that the end of the test takes away.
class SiteButton {
 public:
  SiteButton(const std::string& i_name, const std::string& i_icon,
             const std::string& i_title, const std::string& i_click = "")
      : m_name(i_name) {
    run("globalThis.clicks = globalThis.clicks || {};"
        "globalThis.removers = globalThis.removers || {};"
        "globalThis.clicks['" +
        i_name + "'] = 0;" + "globalThis.removers['" + i_name +
        "'] = ivNav.addButton({icon: '" + i_icon + "', title: '" + i_title +
        "'}, () => { globalThis.clicks['" + i_name + "'] += 1; " + i_click +
        " }); 0");
  }
  SiteButton(const SiteButton&) = delete;
  SiteButton& operator=(const SiteButton&) = delete;
  ~SiteButton() {
    try {
      remove();
    } catch (...) {
      std::fputs("cannot remove the site button\n", stderr);
    }
  }

  void remove() const { run("globalThis.removers['" + m_name + "'](); 0"); }
  int clicks() const { return run("globalThis.clicks['" + m_name + "']"); }

 private:
  std::string m_name;
};

}  // namespace

TEST_CASE("BrowserNav: a page without buttons has none") {
  BrowserNav nav([] {});
  CHECK(nav.buttons().empty());
}

TEST_CASE(
    "BrowserNav: the buttons come in the order that the site added them") {
  const SiteButton home("home", "house", "Home");
  const SiteButton volume("volume", "volume-2", "Sound on");
  BrowserNav nav([] {});
  REQUIRE(nav.buttons().size() == 2U);
  CHECK(nav.buttons()[0].icon == "house");
  CHECK(nav.buttons()[0].title == "Home");
  CHECK(nav.buttons()[1].icon == "volume-2");
  CHECK(nav.buttons()[1].title == "Sound on");
  CHECK(nav.buttons()[0].id != nav.buttons()[1].id);
}

TEST_CASE("BrowserNav: a title keeps its quotes and its non-ASCII letters") {
  const SiteButton button("odd", "house", "Don\\'t \\u00e9\\uc548");
  BrowserNav nav([] {});
  REQUIRE(nav.buttons().size() == 1U);
  CHECK(nav.buttons()[0].title == "Don't \xc3\xa9\xec\x95\x88");
}

TEST_CASE("BrowserNav: a change wakes the page, and the list follows it") {
  int woken = 0;
  BrowserNav nav([&woken] { ++woken; });
  CHECK(nav.buttons().empty());
  {
    const SiteButton button("late", "house", "Late");
    CHECK(woken == 1);
    CHECK(nav.buttons().size() == 1U);
  }
  CHECK(woken == 2);
  CHECK(nav.buttons().empty());
}

TEST_CASE("BrowserNav: a button that was taken away is not listed") {
  const SiteButton keep("keep", "house", "Keep");
  const SiteButton drop("drop", "house", "Drop");
  drop.remove();
  drop.remove();  // twice does nothing
  BrowserNav nav([] {});
  REQUIRE(nav.buttons().size() == 1U);
  CHECK(nav.buttons()[0].title == "Keep");
}

TEST_CASE("BrowserNav: a press runs the click of that button only") {
  const SiteButton first("first", "house", "First");
  const SiteButton second("second", "house", "Second");
  BrowserNav nav([] {});
  BrowserNav::press(nav.buttons()[1].id);
  CHECK(first.clicks() == 0);
  CHECK(second.clicks() == 1);
  BrowserNav::press(nav.buttons()[1].id);
  CHECK(second.clicks() == 2);
}

TEST_CASE("BrowserNav: a press of a button that is gone does nothing") {
  const SiteButton button("gone", "house", "Gone");
  BrowserNav nav([] {});
  const uint32_t id = nav.buttons()[0].id;
  button.remove();
  BrowserNav::press(id);
  CHECK(button.clicks() == 0);
}

TEST_CASE("BrowserNav: a click that throws stays in the page") {
  const SiteButton bad("bad", "house", "Bad", "throw new Error('no');");
  BrowserNav nav([] {});
  BrowserNav::press(nav.buttons()[0].id);
  CHECK(bad.clicks() == 1);
}

TEST_CASE("ivNav: a wrong button is refused where the site made it") {
  CHECK(run("try { ivNav.addButton({icon: 'house'}, () => {}); 0 } "
            "catch (e) { e instanceof TypeError ? 1 : 2 }") == 1);
  CHECK(run("try { ivNav.addButton({icon: 'house', title: 'x'}, 5); 0 } "
            "catch (e) { e instanceof TypeError ? 1 : 2 }") == 1);
  BrowserNav nav([] {});
  CHECK(nav.buttons().empty());
}

TEST_CASE("BrowserNav::parse: reads the records, and skips a bad one") {
  const std::string text =
      "1\x1f"
      "house\x1f"
      "Home\x1f\x1e"
      "x\x1f"
      "house\x1f"
      "Bad id\x1f\x1e"
      "2\x1f"
      "cog\x1f"
      "Set\x1f\x1e"
      "3\x1f"
      "cut";
  const auto buttons = BrowserNav::parse(text);
  REQUIRE(buttons.size() == 2U);
  CHECK(buttons[0].id == 1U);
  CHECK(buttons[0].title == "Home");
  CHECK(buttons[1].id == 2U);
  CHECK(buttons[1].icon == "cog");
}

}  // namespace iv::platform
