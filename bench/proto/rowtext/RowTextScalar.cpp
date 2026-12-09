#include "RowBuilder.h"

namespace iv::proto {

void rowsScalar(const logcat::ColumnBlock& i_block, RowsOut& o_out) {
  detail::buildRows(i_block, o_out, detail::MemcpyCopy{});
}

namespace {

// A copy that rounds its size up to 16 bytes, as the Highway one does to a
// vector: each step is a fixed-size memcpy, which the compiler makes a load and
// a store of a vector register.
struct Wide16Copy {
  void operator()(char* const o_to, const char* const i_from,
                  const size_t i_size, const char* const i_end) const {
    constexpr size_t BLOCK = 16U;
    const size_t padded = (i_size + BLOCK - 1U) & ~(BLOCK - 1U);
    if (i_from + padded > i_end) {
      std::memcpy(o_to, i_from, i_size);
      return;
    }
    for (size_t at = 0U; at < i_size; at += BLOCK) {
      std::memcpy(o_to + at, i_from + at, BLOCK);
    }
  }
};

}  // namespace

void rowsWide16(const logcat::ColumnBlock& i_block, RowsOut& o_out) {
  detail::buildRows(i_block, o_out, Wide16Copy{});
}

}  // namespace iv::proto
