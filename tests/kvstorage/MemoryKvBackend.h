#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ports/KvBackend.h"

namespace iv::kvstorage {

// A backend in memory, which a test can make fail.
class MemoryKvBackend final : public ports::KvBackend {
 public:
  std::vector<std::string> list() override {
    std::vector<std::string> names;
    names.reserve(texts.size());
    for (const auto& [name, text] : texts) {
      names.push_back(name);
    }
    return names;
  }

  std::expected<std::optional<std::string>, base::Error> load(
      const std::string_view i_section) override {
    const auto found = texts.find(std::string(i_section));
    if (found == texts.end()) {
      return std::nullopt;
    }
    return found->second;
  }

  std::expected<void, base::Error> save(
      const ports::KvSection& i_section) override {
    if (failures > 0) {
      --failures;
      return std::unexpected(base::Error{base::ERROR_CODE_IO, "disk full"});
    }
    texts[std::string(i_section.name)] = std::string(i_section.text);
    ++saves;
    return {};
  }

  void setAside(const std::string_view i_section) override {
    const auto found = texts.find(std::string(i_section));
    if (found == texts.end()) {
      return;
    }
    texts[std::string(i_section) + ".bad"] = std::move(found->second);
    texts.erase(found);
    ++setAsides;
  }

  std::map<std::string, std::string> texts;
  int64_t failures = 0;  // the next saves that fail
  int64_t saves = 0;     // the saves that worked
  int64_t setAsides = 0;
};

}  // namespace iv::kvstorage
