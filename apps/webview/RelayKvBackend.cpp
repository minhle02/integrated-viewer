#include "RelayKvBackend.h"

#include <utility>

namespace iv::webview {
namespace {

constexpr std::string_view BAD_SUFFIX = ".bad";

}  // namespace

RelayKvBackend::RelayKvBackend(Sections i_sections, Send i_send)
    : m_sections(std::move(i_sections)), m_send(std::move(i_send)) {}

RelayKvBackend::Sections RelayKvBackend::sectionsOf(std::string_view i_bytes) {
  Sections sections;
  while (!i_bytes.empty()) {
    const size_t nameEnd = i_bytes.find('\0');
    if (nameEnd == std::string_view::npos) {
      break;
    }
    const std::string_view name = i_bytes.substr(0U, nameEnd);
    i_bytes.remove_prefix(nameEnd + 1U);
    const size_t textEnd = i_bytes.find('\0');
    if (textEnd == std::string_view::npos) {
      break;
    }
    sections[std::string(name)] = std::string(i_bytes.substr(0U, textEnd));
    i_bytes.remove_prefix(textEnd + 1U);
  }
  return sections;
}

std::vector<std::string> RelayKvBackend::list() {
  std::vector<std::string> names;
  for (const auto& [name, text] : m_sections) {
    if (!name.ends_with(BAD_SUFFIX)) {
      names.push_back(name);
    }
  }
  return names;
}

std::expected<std::optional<std::string>, base::Error> RelayKvBackend::load(
    const std::string_view i_section) {
  const auto found = m_sections.find(std::string(i_section));
  if (found == m_sections.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::expected<void, base::Error> RelayKvBackend::save(
    const ports::KvSection& i_section) {
  m_sections[std::string(i_section.name)] = std::string(i_section.text);
  m_send(i_section.name, i_section.text);
  return {};
}

void RelayKvBackend::stored(const std::string_view i_section,
                            const std::optional<std::string_view>& i_text) {
  if (i_text.has_value()) {
    m_sections[std::string(i_section)] = std::string(*i_text);
  } else {
    m_sections.erase(std::string(i_section));
  }
}

void RelayKvBackend::stored(const std::string_view i_bytes,
                            const bool i_present) {
  const size_t nameEnd = i_bytes.find('\0');
  if (nameEnd == std::string_view::npos) {
    return;
  }
  const std::string_view name = i_bytes.substr(0U, nameEnd);
  if (i_present) {
    stored(name, i_bytes.substr(nameEnd + 1U));
  } else {
    stored(name, std::nullopt);
  }
}

void RelayKvBackend::setAside(const std::string_view i_section) {
  const auto found = m_sections.find(std::string(i_section));
  if (found == m_sections.end()) {
    return;
  }
  m_send(std::string(i_section) + std::string(BAD_SUFFIX), found->second);
  m_send(i_section, std::nullopt);
  m_sections.erase(found);
}

}  // namespace iv::webview
