#include "LogDrop.h"

#include <utility>

#include "iv/ui/Dialog.h"
#include "iv/ui/DropSign.h"

namespace iv::apps {

LogDrop::LogDrop(Links i_links) : m_links(std::move(i_links)) {}

void LogDrop::draw(const std::optional<logcat::DropZone>& i_zone,
                   const ui::Look& i_look) {
  m_zone = ui::Dialog::isOpen() ? std::nullopt : i_zone;
  const std::optional<logcat::DropPoint> at = m_links.dragAt();
  if (m_zone && at) {
    ui::DropSign::draw({.left = m_zone->left,
                        .top = m_zone->top,
                        .right = m_zone->right,
                        .bottom = m_zone->bottom,
                        .text = "Drop to open logs",
                        .over = m_zone->contains(*at)},
                       i_look);
  }
}

bool LogDrop::accepts(const logcat::DropPoint i_at) const {
  return m_zone && m_zone->contains(i_at);
}

void LogDrop::dropped(logcat::DroppedItems i_items) {
  if (!m_zone) {
    return;
  }
  if (!i_items.folders.empty()) {
    m_links.showFilesTab();
    m_links.send(
        logcat::ToExplorer{logcat::FoldersDropped{std::move(i_items.folders)}});
  }
  if (!i_items.files.empty()) {
    m_links.send(
        logcat::ToFiles{logcat::FilesChosen{std::move(i_items.files)}});
  }
}

}  // namespace iv::apps
