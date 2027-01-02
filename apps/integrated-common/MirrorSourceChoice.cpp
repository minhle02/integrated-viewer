#include "MirrorSourceChoice.h"

#include <algorithm>
#include <utility>
#include <variant>
#include <vector>

#include "iv/plugin/host/ConnectionSettings.h"

namespace iv::apps {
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

MirrorSourceChoice::MirrorSourceChoice(
    kvstorage::Store* const o_store,
    std::function<std::vector<PluginMirror>()> i_offered,
    std::function<void()> i_changed)
    : m_store(o_store),
      m_plugins(std::move(i_offered)),
      m_changed(std::move(i_changed)),
      m_picked(plugin::ConnectionSettings::readMirror(o_store)) {
  if (m_picked && !isSource(*m_picked)) {
    m_picked.reset();
  }
}

bool MirrorSourceChoice::isSource(const std::string_view i_value) const {
  return i_value == BUILT_IN ||
         (m_plugins ? i_value.contains('/') : i_value == SITE);
}

std::vector<options::OptionChoice> MirrorSourceChoice::offers() const {
  std::vector<options::OptionChoice> out;
  if (m_site) {
    out.push_back({.value = std::string(SITE), .label = m_site->title});
  }
  if (m_plugins) {
    for (PluginMirror& mirror : m_plugins()) {
      out.push_back(
          {.value = std::move(mirror.value), .label = std::move(mirror.title)});
    }
  }
  return out;
}

std::string_view MirrorSourceChoice::value() const {
  return m_picked ? std::string_view(*m_picked) : fallback();
}

std::string_view MirrorSourceChoice::fallback() const {
  return m_site && m_site->isDefault ? SITE : BUILT_IN;
}

bool MirrorSourceChoice::isOffered() const {
  return usesShared() || !offers().empty();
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
  std::vector<options::OptionChoice> choices = offers();
  // The picked source stays in the list when nothing offers it.
  if (usesShared() &&
      std::ranges::find(choices, value(), &options::OptionChoice::value) ==
          choices.end()) {
    const std::string name = m_plugins ? std::string(value()) : "Shared mirror";
    choices.push_back(
        {.value = std::string(value()), .label = name + " (missing)"});
  }
  std::string description =
      "Built-in starts a scrcpy of your own on the device. A shared mirror is "
      "one scrcpy for all its users. A switch stops the mirrors.";
  if (m_plugins) {
    description +=
        " The mirror of a plugin can also change the ADB source, which ends "
        "each open connection.";
  }
  choices.insert(choices.begin(),
                 {.value = std::string(BUILT_IN), .label = "Built-in scrcpy"});
  return {
      .spec = {.key = std::string(KEY),
               .title = "Mirror source",
               .description = std::move(description),
               .kind = options::OPTION_KIND_CHOICE,
               .fallback = std::string(fallback()),
               .min = std::nullopt,
               .max = std::nullopt,
               .choices = std::move(choices)},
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
