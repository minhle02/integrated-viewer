// Must NOT compile: see CMakeLists.txt.
#include "Provider.h"

namespace iv::cli {

class Unregistered {};

void requestUnregistered() { Provider<Unregistered>::create(); }

}  // namespace iv::cli
