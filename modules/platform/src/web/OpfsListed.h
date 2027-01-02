#pragma once

#include <string>

namespace iv::platform {

// A file or a folder of OPFS, as ivWebOpfsList and ivWebOpfsListFolders list
// it into a vector of these. A folder has no time and no size.
struct OpfsListed {
  std::string name;
  double writtenMs = 0.0;  // when it was last written, in ms since 1970
  double sizeBytes = 0.0;
};

}  // namespace iv::platform
