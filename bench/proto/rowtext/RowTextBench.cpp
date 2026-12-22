// Times rows of text made from the columns of cached blocks, three ways, and
// checks that they are the same bytes.
//
//   iv_rowtext_proto <a .log file> [repeats]
//
// The file is cut into blocks of 1 MB, as the engine cuts it, encoded and
// decoded into columns; then each way of making the rows runs over all the
// blocks, on one thread.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "RowBuilder.h"
#include "cache/BlockCodec.h"
#include "iv/logcat/core/LogLineParser.h"

namespace {

using namespace iv;
using Clock = std::chrono::steady_clock;

constexpr size_t BLOCK_BYTES = size_t{1} << 20U;

// The blocks of a file as columns.
std::vector<logcat::ColumnBlock> blocksOf(const std::string& i_text) {
  std::vector<logcat::ColumnBlock> blocks;
  logcat::BlockCodec codec;
  std::vector<logcat::LogLine> lines;
  std::vector<uint32_t> lengths;
  size_t offset = 0U;
  size_t bytes = 0U;
  std::string_view date;
  const auto flush = [&] {
    if (lines.empty()) {
      return;
    }
    auto encoded = codec.encode(lines, lengths, offset - bytes);
    if (!encoded) {
      std::println(stderr, "cannot encode: {}", encoded.error().message);
      std::exit(1);
    }
    blocks.emplace_back();
    if (!codec.decodeColumns(encoded->bytes, encoded->record,
                             logcat::ColumnParts::all(), blocks.back())) {
      std::println(stderr, "cannot decode");
      std::exit(1);
    }
    lines.clear();
    lengths.clear();
    bytes = 0U;
    date = {};
  };
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const size_t length =
        end == std::string_view::npos ? rest.size() : end + 1U;
    logcat::LogLine line = logcat::LogLineParser::read(rest.substr(0U, end));
    if (line.level != logcat::LOG_LEVEL_UNKNOWN) {
      if (!date.empty() && line.date != date) {
        flush();  // a block holds one date
      }
      date = line.date;
    }
    lines.push_back(line);
    lengths.push_back(static_cast<uint32_t>(length));
    bytes += length;
    offset += length;
    rest.remove_prefix(length);
    if (bytes >= BLOCK_BYTES) {
      flush();
    }
  }
  flush();
  return blocks;
}

using Way = void (*)(const logcat::ColumnBlock&, proto::RowsOut&);

// The same as rowsWide16, with a new buffer for every block, which is made and
// filled with zeros and given back: what a buffer that is not kept costs.
void rowsWide16Fresh(const logcat::ColumnBlock& i_block, proto::RowsOut&) {
  proto::RowsOut fresh;
  proto::rowsWide16(i_block, fresh);
}

double seconds(const std::vector<logcat::ColumnBlock>& i_blocks,
               const Way i_way, std::vector<proto::RowsOut>& io_outs) {
  const auto start = Clock::now();
  for (size_t block = 0U; block < i_blocks.size(); ++block) {
    i_way(i_blocks[block], io_outs[block % io_outs.size()]);
  }
  return std::chrono::duration<double>(Clock::now() - start).count();
}

}  // namespace

int main(int i_count, char** i_arguments) {
  if (i_count < 2) {
    std::println(stderr, "usage: iv_rowtext_proto <file.log> [repeats]");
    return 2;
  }
  const int repeats = i_count > 2 ? std::atoi(i_arguments[2]) : 9;
  std::ifstream file(i_arguments[1], std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  const std::vector<logcat::ColumnBlock> blocks = blocksOf(text);
  size_t lines = 0U;
  for (const logcat::ColumnBlock& block : blocks) {
    lines += block.lineCount;
  }
  std::println("{}: {} blocks, {} lines, {:.1f} MB of text; highway target {}",
               i_arguments[1], blocks.size(), lines,
               static_cast<double>(text.size()) / 1e6,
               proto::highwayTargetName());

  // The same bytes?
  size_t different = 0U;
  size_t outBytes = 0U;
  {
    proto::RowsOut reference;
    proto::RowsOut scalar;
    proto::RowsOut wide16;
    proto::RowsOut highway;
    for (const logcat::ColumnBlock& block : blocks) {
      proto::rowsReference(block, reference);
      proto::rowsScalar(block, scalar);
      proto::rowsWide16(block, wide16);
      proto::rowsHighway(block, highway);
      outBytes += reference.size;
      const auto same = [&reference](const proto::RowsOut& i_other) {
        return i_other.size == reference.size &&
               i_other.starts == reference.starts &&
               std::memcmp(i_other.text.data(), reference.text.data(),
                           reference.size) == 0;
      };
      different += same(scalar) ? 0U : 1U;
      different += same(wide16) ? 0U : 1U;
      different += same(highway) ? 0U : 1U;
    }
  }
  std::println("rows: {:.1f} MB; blocks that differ from the reference: {}",
               static_cast<double>(outBytes) / 1e6, different);
  if (different != 0U) {
    return 1;
  }

  struct Named {
    const char* name;
    Way way;
  };
  const Named ways[] = {
      {"reference (LogLine + LogLineReconstructor)", proto::rowsReference},
      {"scalar, two passes, memcpy", proto::rowsScalar},
      {"plain C++, 16-byte wide copies", proto::rowsWide16},
      {"highway, wide copies", proto::rowsHighway},
      {"plain C++ wide, a new buffer a block", rowsWide16Fresh}};
  std::vector<proto::RowsOut> outs(1U);
  // Interleaved, so that a machine that warms up does not favour the last.
  std::vector<std::vector<double>> times(std::size(ways));
  for (int repeat = 0; repeat < repeats; ++repeat) {
    for (size_t way = 0U; way < std::size(ways); ++way) {
      times[way].push_back(seconds(blocks, ways[way].way, outs));
    }
  }
  for (size_t way = 0U; way < std::size(ways); ++way) {
    std::ranges::sort(times[way]);
    const double best = times[way].front();
    const double median = times[way][times[way].size() / 2U];
    std::println(
        "{:32s} best {:7.1f} ms, median {:7.1f} ms: {:6.2f} GB/s of rows, "
        "{:5.1f} ns a line",
        ways[way].name, best * 1e3, median * 1e3,
        static_cast<double>(outBytes) / best / 1e9,
        best * 1e9 / static_cast<double>(lines));
  }
  return 0;
}
