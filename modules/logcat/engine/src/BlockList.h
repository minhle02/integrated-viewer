#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "LayeredBlock.h"

namespace iv::logcat {

// A change to one block of a list.
struct BlockChange {
  size_t index = 0U;
  std::shared_ptr<const LayeredBlock> before;  // none for a block added
  std::shared_ptr<const LayeredBlock> after;
};

// The blocks committed so far, in order, so that the block of number n is at
// index n, and where each file starts among their lines.
class BlockList {
 public:
  explicit BlockList(const uint32_t i_fileCount);

  // Takes the block that comes next, and sets its first line. With i_tail it is
  // the open tail of a capture, which what comes after it takes the place of:
  // the same lines and more.
  BlockChange commit(LayeredBlock i_block, const bool i_tail);

  // Puts in place of a block the same one, checked again.
  BlockChange replace(const size_t i_index,
                      std::shared_ptr<const LayeredBlock> i_block);

  size_t size() const { return m_blocks.size(); }

  const std::shared_ptr<const LayeredBlock>& at(const size_t i_index) const {
    return m_blocks.at(i_index);
  }

  // Whether the block at the index is still the one i_block was made from:
  // a capture's tail may have been replaced since.
  bool isCurrent(const size_t i_index, const LayeredBlock& i_block) const;

  // The file of the last block added.
  uint32_t lastFile() const { return m_fileIndex; }

  // Lines of all files.
  uint64_t lineCount() const { return m_lineCount; }

  // Bytes of the last block's file that are in blocks.
  uint64_t addedSize() const { return m_addedSize; }

  // The number of lines before the file, set once it has blocks.
  uint64_t fileStart(const uint32_t i_file) const {
    return m_fileStarts.at(i_file);
  }

 private:
  BlockChange append(LayeredBlock i_block);
  BlockChange replaceTail(LayeredBlock i_block);

  std::vector<std::shared_ptr<const LayeredBlock>> m_blocks;
  std::vector<uint64_t> m_fileStarts;  // one per file
  uint32_t m_fileIndex = 0U;           // file of the last block added
  uint64_t m_fileLines = 0U;           // lines added of that file
  uint64_t m_lineCount = 0U;           // lines added of all files
  uint64_t m_addedSize = 0U;
  bool m_lastIsTail = false;  // the last block added is the tail
};

}  // namespace iv::logcat
