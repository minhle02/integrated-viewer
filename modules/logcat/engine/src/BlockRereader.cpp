#include "BlockRereader.h"

#include <utility>

#include "BlockProcessor.h"

namespace iv::logcat {

BlockRereader::BlockRereader(ports::FileSystem& i_files,
                             std::vector<std::filesystem::path> i_paths,
                             std::shared_ptr<const CacheFolders> i_caches)
    : m_files(i_files),
      m_paths(std::move(i_paths)),
      m_caches(std::move(i_caches)) {}

std::expected<void, base::Error> BlockRereader::read(
    const LayeredBlock& i_block, const DecodePart i_part,
    std::vector<std::byte>& o_bytes) {
  const uint32_t file = i_block.position.fileIndex;
  if (i_block.packed) {
    const BlockRecord& record = *i_block.packed;
    if (m_packFile != file || m_pack->size() < record.packEnd()) {
      auto opened = m_caches->at(file)->read(ports::CACHE_FILE_PACK);
      if (!opened) {
        return std::unexpected(std::move(opened.error()));
      }
      m_pack = std::move(*opened);
      m_packFile = file;
    }
    o_bytes.resize(static_cast<size_t>(BlockCodec::bytesFor(record, i_part)));
    return BlockProcessor::readExactly(*m_pack, record.packOffset, o_bytes);
  }
  // A capture may have grown since the file was opened, and an open file may
  // not see what was added after.
  const bool grown =
      m_source != nullptr &&
      i_block.position.offset + i_block.byteCount > m_source->size();
  if (m_openFile != file || grown) {
    auto opened = m_files.open(m_paths.at(file));
    if (!opened) {
      return std::unexpected(std::move(opened.error()));
    }
    m_source = std::move(*opened);
    m_openFile = file;
  }
  o_bytes.resize(static_cast<size_t>(i_block.byteCount));
  return BlockProcessor::readExactly(*m_source, i_block.position.offset,
                                     o_bytes);
}

}  // namespace iv::logcat
