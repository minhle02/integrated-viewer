#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "LayeredBlock.h"
#include "cache/BlockCodec.h"
#include "cache/CacheFolders.h"
#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Reads blocks of a load again, to evaluate layers on them: from the file, or
// for a block of the cache its frames from the pack. It keeps the file it read
// last open, and opens it again if a block reaches past what it saw. One
// thread at a time may use it.
class BlockRereader {
 public:
  // i_paths is the list the blocks were loaded from. i_files must outlive the
  // reader.
  BlockRereader(ports::FileSystem& i_files,
                std::vector<std::filesystem::path> i_paths,
                std::shared_ptr<const CacheFolders> i_caches);

  // Fills o_bytes with the bytes of the block, or for a block of the cache
  // with the frames that decoding i_part needs: without the messages, a
  // quarter of the block or so is read.
  std::expected<void, base::Error> read(const LayeredBlock& i_block,
                                        const DecodePart i_part,
                                        std::vector<std::byte>& o_bytes);

 private:
  ports::FileSystem& m_files;
  std::vector<std::filesystem::path> m_paths;
  std::unique_ptr<ports::ByteSource> m_source;
  std::optional<uint32_t> m_openFile;  // the file m_source reads
  std::shared_ptr<const CacheFolders> m_caches;
  std::unique_ptr<ports::ByteSource> m_pack;
  std::optional<uint32_t> m_packFile;  // the file whose pack m_pack reads
};

}  // namespace iv::logcat
