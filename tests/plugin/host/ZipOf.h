#pragma once

// Makes the bytes of a zip file in memory, for the tests of the packs.

#include <miniz.h>

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <utility>
#include <vector>

namespace iv::plugin::test {

using ZipFiles = std::vector<std::pair<std::string, std::string>>;

// A zip of the files, by their paths: a path that ends in "/" is a folder.
inline std::string zipOf(const ZipFiles& i_files) {
  mz_zip_archive zip{};
  REQUIRE(mz_zip_writer_init_heap(&zip, 0U, 0U) != 0);
  for (const auto& [path, text] : i_files) {
    REQUIRE(mz_zip_writer_add_mem(&zip, path.c_str(), text.data(), text.size(),
                                  static_cast<mz_uint>(MZ_DEFAULT_LEVEL)) != 0);
  }
  void* bytes = nullptr;
  size_t size = 0U;
  REQUIRE(mz_zip_writer_finalize_heap_archive(&zip, &bytes, &size) != 0);
  std::string out(static_cast<const char*>(bytes), size);
  mz_free(bytes);
  mz_zip_writer_end(&zip);
  return out;
}

}  // namespace iv::plugin::test
