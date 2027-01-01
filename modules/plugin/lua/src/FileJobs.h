#pragma once

#include <memory>

#include "iv/plugin/core/TempFiles.h"

struct lua_State;

namespace iv::plugin {

// The calls that wait for a FileJob: work on files, or a dialog.
class FileJobs {
 public:
  using Job = std::shared_ptr<FileJob>;

  // Makes the type of the userdata of a job. Called in a protected call.
  static void install(lua_State* o_lua);

  // Pushes an empty job. Before the call that fills it: an error of memory must
  // not lose a job.
  static Job& push(lua_State* o_lua);

  // With the job at the top: waits until it is done. Gives its text, or true if
  // it has none; or nil and its error. The last call of a binding.
  static int wait(lua_State* o_lua);
};

}  // namespace iv::plugin
