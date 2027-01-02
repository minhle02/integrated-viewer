#include "MirrorSourceChoice.h"

#include <utility>
#include <variant>
#include <vector>

#include "iv/plugin/host/ConnectionSettings.h"

namespace iv::apps {
namespace {

bool isSource(const std::string_view i_value) {
  return i_value == MirrorSourceChoice::BUILT_IN ||
         i_value == MirrorSourceChoice::SITE;
}

}  // namespace

MirrorSourceChoice::MirrorSourceChoice(kvstorage::Store* const o_store,
                                       std::optional<SiteMirror> i_site,
                                       std::function<void()> i_changed)
    : m_store(o_store),
      m_site(std::move(i_site)),
      m_changed(std::move(i_changed)),
      m_picked(plugin::ConnectionSettings::readMirror(o_store)) {
  if (m_picked && !isSource(*m_picked)) {
    m_picked.reset();
  }
}

std::string_view MirrorSourceChoice::value() const {
  return m_picked ? std::string_view(*m_picked) : fallback();
}

std::string_view MirrorSourceChoice::fallback() const {
  return m_site && m_site->isDefault ? SITE : BUILT_IN;
}

bool MirrorSourceChoice::isOffered() const {
  return m_site.has_value() || usesSite();
}

void MirrorSourceChoice::pick(const std::optional<std::string>& i_source) {
  if (i_source && !isSource(*i_source)) {
    return;
  }
  const std::string before(value());
  m_picked = i_source;
  if (m_store != nullptr) {
    plugin::ConnectionSettings::writeMirror(*m_store, m_picked);
  }
  if (value() != before) {
    m_changed();
  }
}

options::OptionEntry MirrorSourceChoice::entry() {
  return {
      .spec = {.key = std::string(KEY),
               .title = "Mirror source",
               .description =
                   "Built-in starts a scrcpy of your own on the device. A "
                   "shared mirror is one scrcpy for all its users. A switch "
                   "stops the mirrors.",
               .kind = options::OPTION_KIND_CHOICE,
               .fallback = std::string(fallback()),
               .min = std::nullopt,
               .max = std::nullopt,
               .choices = {{.value = std::string(BUILT_IN),
                            .label = "Built-in scrcpy"},
                           {.value = std::string(SITE),
                            .label = m_site ? m_site->title
                                            : "Shared mirror (missing)"}}},
      .read = [this]() -> options::OptionValue { return std::string(value()); },
      .write = [this](const options::OptionValue& i_value)
          -> std::expected<void, std::string> {
        if (const auto* const source = std::get_if<std::string>(&i_value)) {
          pick(*source);
        }
        return {};
      },
      .reset = [this] { pick(std::nullopt); }};
}

}  // namespace iv::apps
