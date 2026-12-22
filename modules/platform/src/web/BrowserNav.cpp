#include "iv/platform/BrowserNav.h"

#include <emscripten/em_macros.h>

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

constexpr char RECORD_END = '\x1e';
constexpr char FIELD_END = '\x1f';

}  // namespace

extern "C" {

// In BrowserNav.js. Starts the calls of ivWebNavChanged with i_wake, if the
// page has window.ivNav.
void ivWebNavAttach(void* i_wake);
void ivWebNavDetach();
// The version of the list: it changes with the list.
double ivWebNavVersion();
// The list as BrowserNav::parse reads it, made with malloc.
char* ivWebNavList();
void ivWebNavPress(uint32_t i_id);

// From BrowserNav.js, when the list changes. i_wake is the BrowserNav's.
EMSCRIPTEN_KEEPALIVE void ivWebNavChanged(void* const i_wake) {
  (*static_cast<std::function<void()>*>(i_wake))();
}

}  // extern "C"

namespace iv::platform {

BrowserNav::BrowserNav(std::function<void()> i_wake)
    : m_wake(std::move(i_wake)) {
  ivWebNavAttach(&m_wake);
}

BrowserNav::~BrowserNav() { ivWebNavDetach(); }

const std::vector<NavButton>& BrowserNav::buttons() {
  const double version = ivWebNavVersion();
  if (version != m_version) {
    m_version = version;
    const std::unique_ptr<char, decltype(&std::free)> text(ivWebNavList(),
                                                           &std::free);
    m_buttons = text == nullptr ? std::vector<NavButton>{}
                                : parse(std::string(text.get()));
  }
  return m_buttons;
}

void BrowserNav::press(const uint32_t i_id) { ivWebNavPress(i_id); }

std::vector<NavButton> BrowserNav::parse(const std::string& i_text) {
  std::vector<NavButton> buttons;
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find(RECORD_END);
    if (end == std::string_view::npos) {
      break;  // a record that is not whole is not one
    }
    std::string_view record = rest.substr(0U, end);
    rest.remove_prefix(end + 1U);
    std::string_view fields[3];
    bool whole = true;
    for (std::string_view& field : fields) {
      const size_t stop = record.find(FIELD_END);
      if (stop == std::string_view::npos) {
        whole = false;
        break;
      }
      field = record.substr(0U, stop);
      record.remove_prefix(stop + 1U);
    }
    NavButton button;
    const auto [last, error] = std::from_chars(
        fields[0].data(), fields[0].data() + fields[0].size(), button.id);
    if (!whole || error != std::errc{} ||
        last != fields[0].data() + fields[0].size()) {
      continue;
    }
    button.icon = std::string(fields[1]);
    button.title = std::string(fields[2]);
    buttons.push_back(std::move(button));
  }
  return buttons;
}

}  // namespace iv::platform
