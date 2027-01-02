#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/options/OptionCatalog.h"

namespace iv::apps {

// The shared mirror that the site of the page offers.
struct SiteMirror {
  std::string title;       // the choice on the settings page
  bool isDefault = false;  // used until the user picks a source
};

// A shared mirror that the plugins offer.
struct PluginMirror {
  std::string value;  // "plugin/id"
  std::string title;  // the choice on the settings page
};

// Where the mirrors of the window come from: the app's own scrcpy, or a shared
// mirror, of the site on the web and of a plugin on desktop. It keeps what the
// user picks.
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
  // On desktop. i_offered gives what the plugins offer now, and is asked when
  // it matters.
  MirrorSourceChoice(kvstorage::Store* o_store,
                     std::function<std::vector<PluginMirror>()> i_offered,
                     std::function<void()> i_changed);

  // The source that is used: what the user picked, else the default.
  std::string_view value() const;
  bool usesShared() const { return value() != BUILT_IN; }

  // Whether there is a choice to show: a shared mirror is offered, or is still
  // picked from when it was.
  bool isOffered() const;

  // BUILT_IN, SITE on the web, or "plugin/id" on desktop. Nothing: back to the
  // default. Any other is ignored.
  void pick(const std::optional<std::string>& i_source);

  // The option of the settings page, with what is offered now. It keeps this
  // object.
  options::OptionEntry entry();

 private:
  std::string_view fallback() const;
  bool isSource(std::string_view i_value) const;
  // The shared mirrors that are offered now.
  std::vector<options::OptionChoice> offers() const;

  kvstorage::Store* m_store;
  std::optional<SiteMirror> m_site;
  std::function<std::vector<PluginMirror>()> m_plugins;  // none on the web
  std::function<void()> m_changed;
  std::optional<std::string> m_picked;
};

}  // namespace iv::apps
