#include "BlockList.h"

#include <cassert>
#include <utility>

namespace iv::logcat {

BlockList::BlockList(const uint32_t i_fileCount) : m_fileStarts(i_fileCount) {}

BlockChange BlockList::commit(LayeredBlock i_block, const bool i_tail) {
  const bool replaces = m_lastIsTail;
  m_lastIsTail = i_tail;
  return replaces ? replaceTail(std::move(i_block))
                  : append(std::move(i_block));
}

BlockChange BlockList::replace(const size_t i_index,
                               std::shared_ptr<const LayeredBlock> i_block) {
  std::shared_ptr<const LayeredBlock>& block = m_blocks.at(i_index);
  BlockChange change{i_index, std::move(block), i_block};
  block = std::move(i_block);
  return change;
}

bool BlockList::isCurrent(const size_t i_index,
                          const LayeredBlock& i_block) const {
  const LayeredBlock& now = *m_blocks.at(i_index);
  return now.position.offset == i_block.position.offset &&
         now.byteCount == i_block.byteCount;
}

BlockChange BlockList::append(LayeredBlock i_block) {
  // Files are added in order, so a new index means the next file.
  if (i_block.position.fileIndex != m_fileIndex) {
    m_fileIndex = i_block.position.fileIndex;
    m_fileLines = 0U;
    m_fileStarts.at(m_fileIndex) = m_lineCount;
  }
  i_block.position.firstLine = m_fileLines;
  m_fileLines += i_block.lines->lineCount();
  m_lineCount += i_block.lines->lineCount();
  m_addedSize = i_block.position.offset + i_block.byteCount;
  m_blocks.push_back(std::make_shared<const LayeredBlock>(std::move(i_block)));
  return BlockChange{m_blocks.size() - 1U, nullptr, m_blocks.back()};
}

BlockChange BlockList::replaceTail(LayeredBlock i_block) {
  const size_t index = m_blocks.size() - 1U;
  const LayeredBlock& old = *m_blocks.at(index);
  assert(i_block.position.offset == old.position.offset);
  i_block.position.firstLine = old.position.firstLine;
  const uint64_t added = i_block.lines->lineCount() - old.lines->lineCount();
  m_fileLines += added;
  m_lineCount += added;
  m_addedSize = i_block.position.offset + i_block.byteCount;
  return replace(index,
                 std::make_shared<const LayeredBlock>(std::move(i_block)));
}

}  // namespace iv::logcat
