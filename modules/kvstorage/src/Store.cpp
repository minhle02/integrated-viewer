#include "iv/kvstorage/Store.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

#include "iv/base/Log.h"
#include "iv/kvstorage/Names.h"
#include "iv/kvstorage/TomlCodec.h"

namespace iv::kvstorage {
namespace {

constexpr std::chrono::milliseconds DELAY{500};

base::Error invalid(std::string i_message) {
  return base::Error{base::ERROR_CODE_INVALID_ARGUMENT, std::move(i_message)};
}

}  // namespace

Store Store::open(ports::KvBackend& i_backend) {
  Store store(i_backend);
  for (const std::string& name : i_backend.list()) {
    if (!Names::isSection(name)) {
      continue;
    }
    const auto text = i_backend.load(name);
    if (!text.has_value()) {
      IV_LOG_WARNING("cannot read the settings {}: {}", name,
                     text.error().message);
      continue;
    }
    if (!text->has_value()) {
      continue;
    }
    Slot& slot = store.m_slots[name];
    auto parsed = TomlCodec::parse(**text);
    if (parsed.has_value()) {
      slot.section = std::move(*parsed);
      slot.text = **text;
    } else {
      IV_LOG_WARNING("the settings {} are not TOML, and are set aside: {}",
                     name, parsed.error().message);
      i_backend.setAside(name);
    }
  }
  return store;
}

std::optional<Value> Store::get(const SettingKey& i_setting) const {
  const Section* const found = section(i_setting.section);
  const Value* const value =
      found == nullptr ? nullptr : found->find(i_setting.key);
  if (value == nullptr) {
    return std::nullopt;
  }
  return *value;
}

const Section* Store::section(const std::string_view i_name) const {
  const auto found = m_slots.find(i_name);
  return found == m_slots.end() ? nullptr : &found->second.section;
}

std::expected<void, base::Error> Store::replace(Slot& o_slot, Section i_next) {
  std::string text = TomlCodec::print(i_next);
  if (text.size() > MAX_SECTION_BYTES) {
    return std::unexpected(invalid(
        std::format("the section would have {} bytes, and the most is {}",
                    text.size(), MAX_SECTION_BYTES)));
  }
  o_slot.section = std::move(i_next);
  o_slot.text = std::move(text);
  o_slot.marked = true;
  o_slot.unseen = true;
  ++m_revision;
  return {};
}

std::expected<void, base::Error> Store::set(const SettingKey& i_setting,
                                            Value i_value) {
  const std::string_view name = i_setting.section;
  const std::string_view key = i_setting.key;
  if (!Names::isSection(name)) {
    return std::unexpected(
        invalid(std::format("bad name of a section: '{}'", name)));
  }
  if (!Names::isKey(key) || key == Names::versionKey()) {
    return std::unexpected(
        invalid(std::format("bad name of a key: '{}'", key)));
  }
  const auto found = m_slots.find(name);
  if (found != m_slots.end()) {
    Section next = found->second.section;
    if (!next.set(key, i_value)) {
      return {};
    }
    auto replaced = replace(found->second, std::move(next));
    if (replaced) {
      found->second.changes.insert_or_assign(std::string(key),
                                             std::move(i_value));
    }
    return replaced;
  }
  Section next;
  next.set(key, i_value);
  Slot fresh;
  auto result = replace(fresh, std::move(next));
  if (result.has_value()) {
    fresh.changes.insert_or_assign(std::string(key), std::move(i_value));
    m_slots.emplace(std::string(name), std::move(fresh));
  }
  return result;
}

void Store::remove(const SettingKey& i_setting) {
  const auto found = m_slots.find(i_setting.section);
  if (found == m_slots.end()) {
    return;
  }
  Section next = found->second.section;
  if (next.erase(i_setting.key)) {
    // A section that gets smaller always fits.
    [[maybe_unused]] const auto replaced =
        replace(found->second, std::move(next));
    found->second.changes.insert_or_assign(i_setting.key, std::nullopt);
  }
}

void Store::setVersion(const std::string_view i_section,
                       const int64_t i_version) {
  if (!Names::isSection(i_section)) {
    IV_LOG_WARNING("bad name of a section: '{}'", i_section);
    return;
  }
  auto found = m_slots.find(i_section);
  if (found == m_slots.end()) {
    if (i_version == 0) {
      return;
    }
    found = m_slots.emplace(std::string(i_section), Slot{}).first;
  }
  Section next = found->second.section;
  if (next.setVersion(i_version)) {
    [[maybe_unused]] const auto replaced =
        replace(found->second, std::move(next));
    found->second.versionChanged = true;
  }
}

bool Store::write(const std::string& i_name, Slot& o_slot) {
  // What is stored now, as another window may have changed it. Only the keys
  // that this store changed go on top of it.
  Section merged = o_slot.section;
  const auto loaded = m_backend->load(i_name);
  if (loaded.has_value()) {
    if (loaded->has_value()) {
      auto parsed = TomlCodec::parse(**loaded);
      if (parsed.has_value()) {
        merged = std::move(*parsed);
        for (const auto& [key, value] : o_slot.changes) {
          if (value.has_value()) {
            merged.set(key, *value);
          } else {
            merged.erase(key);
          }
        }
        if (o_slot.versionChanged) {
          merged.setVersion(o_slot.section.version());
        }
      } else {
        IV_LOG_WARNING("the settings {} are not TOML, and are set aside: {}",
                       i_name, parsed.error().message);
        m_backend->setAside(i_name);
      }
    } else {
      // Removed by another window.
      // Only what this store changed is left, in the order of its copy.
      merged = Section();
      for (const Entry& entry : o_slot.section.entries()) {
        const auto changed = o_slot.changes.find(entry.key);
        if (changed == o_slot.changes.end()) {
          continue;
        }
        if (const std::optional<Value>& value = changed->second; value) {
          merged.set(entry.key, *value);
        }
      }
      if (o_slot.versionChanged) {
        merged.setVersion(o_slot.section.version());
      }
    }
  }
  std::string text = TomlCodec::print(merged);
  std::expected<void, base::Error> saved;
  if (text.size() > MAX_SECTION_BYTES) {
    saved = std::unexpected(invalid("the section is too large"));
  } else {
    saved = m_backend->save(ports::KvSection{.name = i_name, .text = text});
  }
  if (saved.has_value()) {
    o_slot.section = std::move(merged);
    o_slot.text = std::move(text);
    o_slot.marked = false;
    o_slot.logged = false;
    o_slot.changes.clear();
    o_slot.versionChanged = false;
    return true;
  }
  // One time for each section, until a write works again.
  if (!o_slot.logged) {
    IV_LOG_WARNING("cannot write the settings {}: {}", i_name,
                   saved.error().message);
    o_slot.logged = true;
  }
  return false;
}

void Store::tick(const TimePoint i_now) {
  for (auto& [name, slot] : m_slots) {
    if (!slot.marked) {
      continue;
    }
    if (slot.unseen) {
      slot.changedAt = i_now;
      slot.unseen = false;
    }
    if (i_now - slot.changedAt >= DELAY && !write(name, slot)) {
      // Again after 0.5 s.
      slot.changedAt = i_now;
    }
  }
}

bool Store::hasPending() const {
  return std::ranges::any_of(
      m_slots, [](const auto& i_entry) { return i_entry.second.marked; });
}

void Store::flush() {
  for (auto& [name, slot] : m_slots) {
    if (slot.marked) {
      write(name, slot);
    }
  }
}

}  // namespace iv::kvstorage
