#pragma once

#include <cstdint>
#include <expected>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::platform {

// The identity of a file on a disk, or picked in a browser: its size, its time,
// and a hash of its first and last 1,000 bytes, which are all it reads. A log
// that was written again almost always differs in one of them.
std::expected<std::string, base::Error> edgeIdentity(
    ports::ByteSource& i_source, int64_t i_modifiedMs);

}  // namespace iv::platform
