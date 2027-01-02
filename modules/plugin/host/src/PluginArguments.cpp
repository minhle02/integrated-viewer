#include "iv/plugin/host/PluginArguments.h"

#include <fstream>
#include <iterator>
#include <system_error>

#include "iv/base/PathText.h"

namespace iv::plugin {

PluginArguments::Values PluginArguments::read(
    const std::filesystem::path& i_folder, const std::string_view i_plugin) {
  Values values;
  if (i_folder.empty()) {
    return values;
  }
  std::error_code error;
  for (std::filesystem::directory_iterator
           it(i_folder / base::PathText::fromUtf8(i_plugin), error),
       end;
       !error && it != end; it.increment(error)) {
    std::ifstream stream(it->path(), std::ios::binary);
    if (stream) {
      values.emplace(base::PathText::utf8(it->path().filename()),
                     std::string(std::istreambuf_iterator<char>(stream),
                                 std::istreambuf_iterator<char>()));
    }
  }
  return values;
}

}  // namespace iv::plugin
