#include "iv/logcat/engine/SearchReader.h"

#include <utility>

#include "iv/logcat/engine/BlockProcessor.h"

namespace iv::logcat {

SearchReader::SearchReader(ports::FileSystem& i_files,
                           std::vector<std::filesystem::path> i_paths)
    : m_files(i_files), m_paths(std::move(i_paths)) {}

std::expected<void, base::Error> SearchReader::read(
    const FilteredBlock& i_block, std::vector<std::byte>& o_bytes) {
  const uint32_t file = i_block.position.fileIndex;
  if (m_openFile != file) {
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
