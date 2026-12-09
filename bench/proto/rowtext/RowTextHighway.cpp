// The texts of a row copied with vectors of Highway: a copy that rounds its
// size up to a whole vector, so that a short text is one or two loads and
// stores and no call. It writes past the end of the text, into the row's room,
// which the next text overwrites. It reads past the end only where the source
// has the room, and copies the bytes exactly where it has not.

#include "RowBuilder.h"

#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "RowTextHighway.cpp"
#include "hwy/foreach_target.h"  // IWYU pragma: keep
#include "hwy/highway.h"

HWY_BEFORE_NAMESPACE();
namespace iv::proto {
namespace HWY_NAMESPACE {
namespace hn = hwy::HWY_NAMESPACE;

struct WideCopy {
  void operator()(char* const o_to, const char* const i_from,
                  const size_t i_size, const char* const i_end) const {
    const hn::ScalableTag<uint8_t> d;
    const size_t lanes = hn::Lanes(d);
    const size_t padded = (i_size + lanes - 1U) & ~(lanes - 1U);
    if (i_from + padded > i_end) {
      std::memcpy(o_to, i_from, i_size);
      return;
    }
    const auto* const from = reinterpret_cast<const uint8_t*>(i_from);
    auto* const to = reinterpret_cast<uint8_t*>(o_to);
    for (size_t at = 0U; at < i_size; at += lanes) {
      hn::StoreU(hn::LoadU(d, from + at), d, to + at);
    }
  }
};

void BuildRows(const logcat::ColumnBlock& i_block, RowsOut& o_out) {
  detail::buildRows(i_block, o_out, WideCopy{});
}

const char* TargetNameOfBuild() { return hwy::TargetName(HWY_TARGET); }

}  // namespace HWY_NAMESPACE
}  // namespace iv::proto
HWY_AFTER_NAMESPACE();

#if HWY_ONCE
namespace iv::proto {

HWY_EXPORT(BuildRows);
HWY_EXPORT(TargetNameOfBuild);

void rowsHighway(const logcat::ColumnBlock& i_block, RowsOut& o_out) {
  HWY_DYNAMIC_DISPATCH(BuildRows)(i_block, o_out);
}

const char* highwayTargetName() {
  return HWY_DYNAMIC_DISPATCH(TargetNameOfBuild)();
}

}  // namespace iv::proto
#endif
