#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <vector>

#include "cache/BlockCodec.h"
#include "cache/BlockRecord.h"
#include "cache/Journal.h"
#include "iv/base/Error.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// The writer of one source's cache. It holds the writer lock as long as it
// lives, and appends: a block's frames to the pack, then its record to the
// journal. One thread at a time may use it.
class CacheWriter {
 public:
  // Starts the cache again from nothing: the journal is cut to a new header,
  // the pack to nothing.
  static std::expected<std::unique_ptr<CacheWriter>, base::Error> create(
      std::shared_ptr<ports::WriterLock> i_lock, ports::CacheFolder& i_folder,
      std::string_view i_identity);

  // Goes on with a cache whose writer stopped: both files are cut to the end
  // of the records kept, which drops what a writer that died left half done.
  static std::expected<std::unique_ptr<CacheWriter>, base::Error> resume(
      std::shared_ptr<ports::WriterLock> i_lock, ports::CacheFolder& i_folder,
      std::string_view i_identity, const std::vector<BlockRecord>& i_records);

  // Appends the block, and gives its record, with where it is in the pack.
  std::expected<BlockRecord, base::Error> write(const EncodedBlock& i_block);

  // Marks the cache as all there is of the source.
  std::expected<void, base::Error> seal(uint64_t i_sourceSize);

 private:
  CacheWriter(std::shared_ptr<ports::WriterLock> i_lock,
              std::unique_ptr<ports::AppendFile> i_journal,
              std::unique_ptr<ports::AppendFile> i_pack);

  std::shared_ptr<ports::WriterLock> m_lock;
  std::unique_ptr<ports::AppendFile> m_journal;
  std::unique_ptr<ports::AppendFile> m_pack;
};

}  // namespace iv::logcat
