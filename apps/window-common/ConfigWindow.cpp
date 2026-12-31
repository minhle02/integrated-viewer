#include "ConfigWindow.h"

#include <string>
#include <utility>

#include "FilterSetsPart.h"
#include "iv/config/app/ExportWriter.h"
#include "iv/config/ui/ConfigView.h"

namespace iv::apps {

ConfigWindow::ConfigWindow(config::ConfigCatalog i_catalog,
                           config::ConfigHost& o_host,
                           kvstorage::Store* const o_store,
                           std::function<void()> i_wake)
    : m_catalog(std::move(i_catalog)),
      m_host(&o_host),
      m_store(o_store),
      m_effects(m_catalog, o_host, o_store),
      m_runtime({}, m_effects, {}, std::move(i_wake)) {}

void ConfigWindow::draw(const ui::Look& i_look) {
  config::ConfigView::draw(m_runtime.state(), i_look, m_runtime.dispatcher());
}

void ConfigWindow::banner(const ui::Look& i_look) {
  config::ConfigView::banner(m_runtime.state(), m_host->canReload(), i_look,
                             m_runtime.dispatcher());
}

void ConfigWindow::importPressed() {
  m_runtime.dispatch(config::ImportOpened{});
}

void ConfigWindow::exportAll() {
  m_runtime.dispatch(config::ExportOpened{
      .snapshot = config::ExportWriter::take(m_catalog, m_store),
      .list = std::nullopt,
      .item = std::nullopt});
}

void ConfigWindow::exportList(const std::string_view i_list,
                              const std::optional<size_t> i_item) {
  config::Snapshot snapshot = config::ExportWriter::take(m_catalog, nullptr);
  std::erase_if(snapshot.lists, [i_list](const config::ListSnapshot& i_each) {
    return i_each.id != i_list;
  });
  m_runtime.dispatch(config::ExportOpened{.snapshot = std::move(snapshot),
                                          .list = std::string(i_list),
                                          .item = i_item});
}

void ConfigWindow::asked(const logcat::FilterTransfer& i_transfer,
                         const logcat::FiltersState& i_filters) {
  if (i_transfer.kind == logcat::TRANSFER_KIND_IMPORT) {
    importPressed();
    return;
  }
  exportList(FilterSetsPart::ID,
             i_transfer.set
                 ? FilterSetsPart::indexOf(i_filters, *i_transfer.set)
                 : std::nullopt);
}

void ConfigWindow::asked(const settingspage::ConfigurationRequest i_request) {
  if (i_request == settingspage::CONFIGURATION_REQUEST_IMPORT) {
    importPressed();
    return;
  }
  exportAll();
}

void ConfigWindow::settingsKept() {
  m_runtime.dispatch(config::SettingsKept{});
}

}  // namespace iv::apps
