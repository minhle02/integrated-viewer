#pragma once

#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ports/KvBackend.h"

namespace iv::webview {

// The sections of one profile for a page that cannot keep them itself, as a
// VSCode webview cannot. The extension gives all sections when the page starts,
// and keeps what the page sends. It also sends each section that another page
// keeps, and stored takes it in. So a load gives what the extension holds, and
// the store merges its changes on the writes of the other pages. i_send is the
// page's line to the extension. It is called with the text
// of a section, or none if the section is gone, and with the name
// "<section>.bad" for a section that is set aside.
class RelayKvBackend final : public ports::KvBackend {
 public:
  using Sections = std::map<std::string, std::string>;
  using Send =
      std::function<void(std::string_view i_section,
                         const std::optional<std::string_view>& i_text)>;

  RelayKvBackend(Sections i_sections, Send i_send);

  // Sections as the page's script gives them: for each one, its name and its
  // text, both in UTF-8 with a zero byte after each. A name with no text after
  // it is dropped.
  static Sections sectionsOf(std::string_view i_bytes);

  std::vector<std::string> list() override;
  std::expected<std::optional<std::string>, base::Error> load(
      std::string_view i_section) override;
  // Never fails: the extension is not asked if it kept the text.
  std::expected<void, base::Error> save(
      const ports::KvSection& i_section) override;
  void setAside(std::string_view i_section) override;

  // Another page kept a section: its text, or none if it removed it. The
  // extension is not told again.
  void stored(std::string_view i_section,
              const std::optional<std::string_view>& i_text);

  // As the page's script gives it: the name, a zero byte, then the text.
  void stored(std::string_view i_bytes, bool i_present);

 private:
  Sections m_sections;
  Send m_send;
};

}  // namespace iv::webview
