#include "cache/CacheWriter.h"

#include <utility>

namespace iv::logcat {

CacheWriter::CacheWriter(std::shared_ptr<ports::WriterLock> i_lock,
                         std::unique_ptr<ports::AppendFile> i_journal,
                         std::unique_ptr<ports::AppendFile> i_pack)
    : m_lock(std::move(i_lock)),
      m_journal(std::move(i_journal)),
      m_pack(std::move(i_pack)) {}

std::expected<std::unique_ptr<CacheWriter>, base::Error> CacheWriter::create(
    std::shared_ptr<ports::WriterLock> i_lock, ports::CacheFolder& i_folder,
    const std::string_view i_identity) {
  auto journal = i_folder.append(ports::CACHE_FILE_JOURNAL, 0U);
  if (!journal) {
    return std::unexpected(std::move(journal.error()));
  }
  auto pack = i_folder.append(ports::CACHE_FILE_PACK, 0U);
  if (!pack) {
    return std::unexpected(std::move(pack.error()));
  }
  if (auto written = (*journal)->append(Journal::header(i_identity));
      !written) {
    return std::unexpected(std::move(written.error()));
  }
  return std::unique_ptr<CacheWriter>(new CacheWriter(
      std::move(i_lock), std::move(*journal), std::move(*pack)));
}

std::expected<std::unique_ptr<CacheWriter>, base::Error> CacheWriter::resume(
    std::shared_ptr<ports::WriterLock> i_lock, ports::CacheFolder& i_folder,
    const std::string_view i_identity,
    const std::vector<BlockRecord>& i_records) {
  // The bytes the kept records take, written as they would be.
  uint64_t journalBytes = Journal::header(i_identity).size();
  uint64_t packBytes = 0U;
  for (const BlockRecord& record : i_records) {
    journalBytes += Journal::record(record).size();
    packBytes = record.packEnd();
  }
  auto journal = i_folder.append(ports::CACHE_FILE_JOURNAL, journalBytes);
  if (!journal) {
    return std::unexpected(std::move(journal.error()));
  }
  auto pack = i_folder.append(ports::CACHE_FILE_PACK, packBytes);
  if (!pack) {
    return std::unexpected(std::move(pack.error()));
  }
  if ((*journal)->size() != journalBytes || (*pack)->size() != packBytes) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, "the cache is shorter than its records say"});
  }
  return std::unique_ptr<CacheWriter>(new CacheWriter(
      std::move(i_lock), std::move(*journal), std::move(*pack)));
}

std::expected<BlockRecord, base::Error> CacheWriter::write(
    const EncodedBlock& i_block) {
  BlockRecord record = i_block.record;
  record.packOffset = m_pack->size();
  if (auto written = m_pack->append(i_block.bytes); !written) {
    return std::unexpected(std::move(written.error()));
  }
  if (auto written = m_journal->append(Journal::record(record)); !written) {
    return std::unexpected(std::move(written.error()));
  }
  return record;
}

std::expected<void, base::Error> CacheWriter::seal(
    const uint64_t i_sourceSize) {
  return m_journal->append(Journal::sealed(i_sourceSize));
}

}  // namespace iv::logcat
