#include "iv/plugin/host/ConnectionSettings.h"

#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

constexpr std::string_view SOURCE_KEY = "source";

kvstorage::SettingKey sourceKey() {
  return {.section = std::string(ConnectionSettings::SECTION),
          .key = std::string(SOURCE_KEY)};
}

}  // namespace

std::string ConnectionSettings::readSource(
    const kvstorage::Store* const i_store) {
  if (i_store == nullptr) {
    return std::string(LOCAL);
  }
  return i_store->getOr(sourceKey(), std::string(LOCAL));
}

void ConnectionSettings::writeSource(kvstorage::Store& o_store,
                                     const std::string_view i_source) {
  if (i_source == LOCAL) {
    o_store.remove(sourceKey());
    return;
  }
  o_store.setVersion(SECTION, VERSION);
  const auto stored = o_store.set(sourceKey(), std::string(i_source));
  if (!stored) {
    IV_LOG_WARNING("the ADB source is not kept: {}", stored.error().message);
  }
}

}  // namespace iv::plugin
