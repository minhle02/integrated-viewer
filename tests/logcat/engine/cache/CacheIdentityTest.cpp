#include <catch2/catch_test_macros.hpp>
#include <string>

#include "../MemoryFileSystem.h"
#include "cache/CacheIdentity.h"

namespace iv::logcat {
namespace {

// The identity of the file as it is in o_files.
std::string identityOf(MemoryFileSystem& o_files) {
  const auto identity = CacheIdentity::of(o_files, "log");
  REQUIRE(identity.has_value());
  return *identity;
}

TEST_CASE("CacheIdentity: what tells a file from another changes it") {
  const std::string text(5000U, 'a');
  MemoryFileSystem files;
  files.add("log", text);
  const std::string first = identityOf(files);
  CHECK(first.size() == 16U);
  CHECK(identityOf(files) == first);

  std::string changed = text;
  changed[10] = 'b';  // in the first 1,000 bytes
  files.add("log", changed);
  CHECK(identityOf(files) != first);

  changed = text;
  changed[4500] = 'b';  // in the last 1,000 bytes
  files.add("log", changed);
  CHECK(identityOf(files) != first);

  files.add("log", text + "a");  // the size
  CHECK(identityOf(files) != first);

  files.add("log", text);
  files.setModified("log", 1234);  // the time
  CHECK(identityOf(files) != first);

  // A byte in the middle is not read.
  changed = text;
  changed[2500] = 'b';
  files.add("log", changed);
  files.setModified("log", 0);
  CHECK(identityOf(files) == first);
}

TEST_CASE("CacheIdentity: a file shorter than 1,000 bytes, and none") {
  MemoryFileSystem files;
  files.add("log", "short");
  CHECK(identityOf(files).size() == 16U);
  files.add("log", "");
  CHECK(identityOf(files).size() == 16U);
  CHECK_FALSE(CacheIdentity::of(files, "absent").has_value());
}

TEST_CASE("CacheIdentity: a capture is known by its name") {
  CHECK(CacheIdentity::ofCapture("/tmp/live/logcat-123.log") ==
        "logcat-123.log");
}

}  // namespace
}  // namespace iv::logcat
