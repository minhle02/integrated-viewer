#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "iv/base/Error.h"
#include "iv/kvstorage/Section.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"
#include "iv/ports/KvBackend.h"

namespace iv::kvstorage {

// The sections of one profile, in memory. A change marks its section. The store
// writes the marked sections through the backend when 0.5 s have passed with no
// change, and when flush is called. It runs on one thread, the UI thread. It
// holds no thread, and it is not a singleton: the main of a target makes it and
// passes it on.
class Store {
 public:
  using TimePoint = std::chrono::steady_clock::time_point;

  // The most that a section may hold, as TOML text.
  static constexpr size_t MAX_SECTION_BYTES = size_t{256} * 1024U;

  // Reads all sections. A section that does not parse is set aside and is
  // empty. i_backend must outlive the store.
  static Store open(ports::KvBackend& i_backend);

  std::optional<Value> get(const SettingKey& i_setting) const;

  // The value if it is there and is a T, else i_default. T is one of the types
  // of a Value: bool, int64_t, double, std::string, List or Records.
  template <class T>
    requires std::is_constructible_v<Value, T>
  T getOr(const SettingKey& i_setting, const T& i_default) const {
    const Section* const found = section(i_setting.section);
    const Value* const value =
        found == nullptr ? nullptr : found->find(i_setting.key);
    const T* const typed = value == nullptr ? nullptr : std::get_if<T>(value);
    return typed == nullptr ? i_default : *typed;
  }

  // Null if there is no such section.
  const Section* section(std::string_view i_name) const;

  // A change marks its section. It is an error if the name of the section or
  // of the key is bad, if the key is "version", or if the section would be
  // larger than MAX_SECTION_BYTES. Then nothing changes.
  std::expected<void, base::Error> set(const SettingKey& i_setting,
                                       Value i_value);
  void remove(const SettingKey& i_setting);
  void setVersion(std::string_view i_section, int64_t i_version);

  // Writes the marked sections that no change has touched for 0.5 s. A change
  // is seen at the first tick after it, which is where the 0.5 s begin.
  void tick(TimePoint i_now);

  // Writes all marked sections now.
  void flush();

  // Grows at each change that this store makes. A caller that compares it with
  // an earlier one knows whether to read the settings again.
  uint64_t revision() const { return m_revision; }

  // Whether a section waits to be written. A caller that sleeps between ticks
  // wakes after 0.5 s while this is true.
  bool hasPending() const;

 private:
  struct Slot {
    Section section;
    std::string text;     // of the section, as it is written
    bool marked = false;  // changed since it was written
    // The keys changed since the last write: the new value, or none for a key
    // that is gone. A write puts these on what the backend then holds.
    std::map<std::string, std::optional<Value>, std::less<>> changes;
    bool versionChanged = false;
    bool unseen = false;    // changed since the last tick
    bool logged = false;    // a failed write was logged
    TimePoint changedAt{};  // when a tick saw the last change
  };

  explicit Store(ports::KvBackend& i_backend) : m_backend(&i_backend) {}

  // Makes i_next the section of the slot, and marks it, if it is small enough.
  std::expected<void, base::Error> replace(Slot& o_slot, Section i_next);
  // Loads the section again, puts the changes of this store on it, and writes
  // it. False if the write failed.
  bool write(const std::string& i_name, Slot& o_slot);

  ports::KvBackend* m_backend;
  std::map<std::string, Slot, std::less<>> m_slots;
  uint64_t m_revision = 0U;
};

}  // namespace iv::kvstorage
