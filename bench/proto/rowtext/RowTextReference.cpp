#include <array>
#include <string>

#include "RowBuilder.h"
#include "iv/logcat/core/LogLineReconstructor.h"

namespace iv::proto {

void rowsReference(const logcat::ColumnBlock& i_block, RowsOut& o_out) {
  const size_t lines = i_block.lineCount;
  o_out.starts.resize(lines + 1U);
  o_out.size = 0U;
  std::string row;
  std::array<char, logcat::CLOCK_TEXT_SIZE> clock{};
  std::vector<char>& text = o_out.text;
  for (size_t line = 0U; line < lines; ++line) {
    o_out.starts[line] = static_cast<uint32_t>(o_out.size);
    logcat::LogLineReconstructor::build(i_block.line(line, clock), row);
    if (text.size() < o_out.size + row.size() + 1U + ROW_SLACK) {
      text.resize((o_out.size + row.size() + 1U + ROW_SLACK) * 2U);
    }
    std::memcpy(text.data() + o_out.size, row.data(), row.size());
    o_out.size += row.size();
    text[o_out.size++] = '\n';
  }
  o_out.starts[lines] = static_cast<uint32_t>(o_out.size);
}

}  // namespace iv::proto
