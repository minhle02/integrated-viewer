#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"

namespace iv::ports {

// The text of one section, with its name. The two travel together, so a call
// cannot give them in the wrong order.
struct KvSection {
  std::string_view name;
  std::string_view text;
};

// Reads and writes the text of the sections of one profile. It knows only text:
// it does not parse it. The UI thread calls it.
class KvBackend {
 public:
  virtual ~KvBackend() = default;

  // The names of the sections that exist, in no order.
  virtual std::vector<std::string> list() = 0;

  // The text of a section. None if the section does not exist.
  virtual std::expected<std::optional<std::string>, base::Error> load(
      std::string_view i_section) = 0;

  // Replaces the text of a section. If the write fails, the old text stays.
  virtual std::expected<void, base::Error> save(const KvSection& i_section) = 0;

  // Keeps the text of a section that does not parse, as "<section>.bad", and
  // takes the section away.
  virtual void setAside(std::string_view i_section) = 0;
};

}  // namespace iv::ports
