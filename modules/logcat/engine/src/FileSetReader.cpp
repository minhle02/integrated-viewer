#include "iv/logcat/engine/FileSetReader.h"

#include <cassert>
#include <utility>

namespace iv::logcat {

FileSetReader::FileSetReader(ports::FileSystem& i_files,
                             std::vector<std::filesystem::path> i_paths,
                             const size_t i_blockSize)
    : m_files(i_files), m_paths(std::move(i_paths)), m_blockSize(i_blockSize) {
  assert(i_blockSize > 0U);
}

std::expected<std::optional<FileBlock>, FileError> FileSetReader::next(
    std::vector<std::byte>& o_buffer) {
  while (m_index < m_paths.size()) {
    const auto fileIndex = static_cast<uint32_t>(m_index);
    if (!m_reader) {
      auto source = m_files.open(m_paths[m_index]);
      if (!source) {
        closeFile();
        return std::unexpected(FileError{fileIndex, std::move(source.error())});
      }
      m_source = std::move(*source);
      m_reader.emplace(*m_source, m_blockSize);
    }

    auto block = m_reader->next(o_buffer);
    if (!block) {
      closeFile();
      return std::unexpected(FileError{fileIndex, std::move(block.error())});
    }
    if (*block) {
      return FileBlock{fileIndex, m_source->size(), **block};
    }
    closeFile();  // this file has no more
  }
  return std::nullopt;
}

void FileSetReader::closeFile() {
  m_reader.reset();  // before the source it reads
  m_source.reset();
  ++m_index;
}

}  // namespace iv::logcat
