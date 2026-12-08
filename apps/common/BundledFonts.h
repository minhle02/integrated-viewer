#pragma once

#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/platform/MappedFile.h"
#include "iv/ui/Fonts.h"

namespace iv::apps {

// The font files, mapped. Dear ImGui reads them for as long as it lives, so
// they must outlive the window.
struct FontFiles {
  std::unique_ptr<platform::MappedFile> text;
  std::unique_ptr<platform::MappedFile> textStrong;
  std::unique_ptr<platform::MappedFile> log;
  std::unique_ptr<platform::MappedFile> logStrong;
  std::unique_ptr<platform::MappedFile> icons;
  // Hangul: the bundled font, else the system's; null if neither opens.
  std::unique_ptr<platform::MappedFile> korean;
  // Arabic, bundled; null if it is missing.
  std::unique_ptr<platform::MappedFile> arabic;
};

// What the apps with a window share: where their fonts come from.
class BundledFonts {
 public:
  // The bundled fonts, from beside the program. Fails if one of the Latin or
  // icon fonts is missing.
  static std::expected<FontFiles, base::Error> open();

  // Their bytes, as the UI kit takes them.
  static ui::FontData data(const FontFiles& i_files);
};

}  // namespace iv::apps
