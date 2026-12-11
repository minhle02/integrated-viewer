#include <catch2/catch_test_macros.hpp>
#include <filesystem>

#include "iv/logcat/app/volumes/Volumes.h"

namespace iv::logcat {
namespace {

// A volume that only lists.
VolumeOps listing() {
  VolumeOps ops;
  ops.list = [](const std::filesystem::path&, const VolumeOps::ListDone&) {};
  return ops;
}

VolumeSpec specOf(const ports::VolumeId i_id) {
  VolumeSpec spec;
  spec.id = i_id;
  return spec;
}

TEST_CASE("Volumes says what a volume deletes from what it can do") {
  Volumes volumes;
  VolumeOps ops = listing();
  ops.removeFiles = [](const std::vector<std::filesystem::path>&,
                       const VolumeOps::FilesRemoved&) {};
  volumes.add(specOf(ports::VOLUME_ID_CAPTURES), ops);

  // What the spec claims is not taken.
  VolumeSpec claims = specOf(ports::VOLUME_ID_FILES);
  claims.deletesFiles = true;
  volumes.add(claims, listing());

  REQUIRE(volumes.specs().size() == 2U);
  CHECK(volumes.specs()[0].id == ports::VOLUME_ID_CAPTURES);
  CHECK(volumes.specs()[0].deletesFiles);
  CHECK_FALSE(volumes.specs()[0].deletesCaches);
  CHECK(volumes.specs()[1].id == ports::VOLUME_ID_FILES);
  CHECK_FALSE(volumes.specs()[1].deletesFiles);
}

TEST_CASE("Volumes has nothing for a volume that was not added") {
  const Volumes volumes;
  CHECK_FALSE(volumes.ops(ports::VOLUME_ID_HOST).list);
  CHECK(volumes.specs().empty());
}

}  // namespace
}  // namespace iv::logcat
