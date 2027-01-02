#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/options/OptionCatalog.h"

namespace iv::apps {

// The shared mirror that the site of the page offers.
struct SiteMirror {
  std::string title;       // the choice on the settings page
  bool isDefault = false;  // used until the user picks a source
};

// Where the mirrors of the window come from: the app's own scrcpy, or the
// shared mirror of the site. It keeps what the user picks.
class MirrorSourceChoice {
 public:
  static constexpr std::string_view BUILT_IN = "built-in";
  static constexpr std::string_view SITE = "site";
  static constexpr std::string_view KEY = "mirror";

  // With no store, the choice lasts as long as the window. The store must
  // outlive this object. i_changed is called after a change of the source that
  // is used.
  MirrorSourceChoice(kvstorage::Store* o_store,
                     std::optional<SiteMirror> i_site,
                     std::function<void()> i_changed);

  // The source that is used: what the user picked, else the default.
  std::string_view value() const;
  bool usesSite() const { return value() == SITE; }

  // Whether there is a choice to show: the site offers a mirror, or it is
  // still picked from when it did.
  bool isOffered() const;

  // BUILT_IN or SITE. Nothing: back to the default. Any other is ignored.
  void pick(const std::optional<std::string>& i_source);

  // The option of the settings page. It keeps this object.
  options::OptionEntry entry();

 private:
  std::string_view fallback() const;

  kvstorage::Store* m_store;
  std::optional<SiteMirror> m_site;
  std::function<void()> m_changed;
  std::optional<std::string> m_picked;
};

}  // namespace iv::apps
