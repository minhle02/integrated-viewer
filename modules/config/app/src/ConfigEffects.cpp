#include "iv/config/app/ConfigEffects.h"

#include <utility>
#include <variant>

#include "iv/config/app/CatalogLookup.h"
#include "iv/config/app/ImportReader.h"
#include "iv/config/app/PendingImport.h"
#include "iv/kvstorage/DocumentCodec.h"
#include "iv/mvu/Overloaded.h"

namespace iv::config {

void ConfigEffects::run(const ConfigCmd& i_cmd,
                        const mvu::Dispatch<ConfigMsg>& i_dispatch) {
  std::visit(mvu::Overloaded{
                 [this](const SetClipboard& i_set) {
                   m_host->setClipboard(i_set.text);
                 },
                 [this](const SaveFile& i_save) {
                   m_host->saveFile({.name = i_save.name, .text = i_save.text});
                 },
                 [this, &i_dispatch](const ChooseFile&) {
                   m_host->chooseFile(
                       kvstorage::DocumentCodec::MOST_BYTES,
                       [catalog = m_catalog,
                        dispatch = i_dispatch](const ChosenFile& i_file) {
                         if (i_file.error == ConfigHost::CANCELLED) {
                           return;
                         }
                         dispatch.send(DocumentRead{
                             .source = i_file.name,
                             .content = i_file.error.empty()
                                            ? ImportReader::read(i_file.content,
                                                                 *catalog)
                                            : std::unexpected(i_file.error)});
                       });
                 },
                 [this, &i_dispatch](const ReadText& i_read) {
                   i_dispatch.send(DocumentRead{
                       .source = "pasted text",
                       .content = ImportReader::read(i_read.text, *m_catalog)});
                 },
                 [this](const AddItems& i_add) {
                   if (const ListPart* const part =
                           CatalogLookup::list(*m_catalog, i_add.list)) {
                     part->add(i_add.items);
                   }
                 },
                 [this](const KeepPending& i_keep) {
                   if (m_store != nullptr) {
                     PendingImport::keep(*m_store, i_keep.tables);
                   }
                 },
                 [this](const Reload&) {
                   if (m_store != nullptr) {
                     m_store->flush();
                   }
                   m_host->reload();
                 },
             },
             i_cmd);
}

}  // namespace iv::config
