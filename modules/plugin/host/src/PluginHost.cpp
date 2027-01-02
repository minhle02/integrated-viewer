#include "iv/plugin/host/PluginHost.h"

#include <algorithm>
#include <expected>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "iv/base/Log.h"
#include "iv/plugin/host/ConnectionSettings.h"
#include "iv/plugin/host/FolderAssetSource.h"
#include "iv/plugin/host/KvOptionStore.h"
#include "iv/plugin/host/PackUnpacker.h"
#include "iv/plugin/host/PluginArguments.h"

namespace iv::plugin {
namespace {

constexpr const char* MANIFEST_NAME = "plugin.toml";

bool isPack(const std::filesystem::path& i_path) {
  return i_path.extension() == PackUnpacker::EXTENSION;
}

// The plugins inside a folder, by name: the folders that have a plugin.toml,
// and the packs.
std::vector<std::filesystem::path> pluginsIn(
    const std::filesystem::path& i_folder) {
  std::vector<std::filesystem::path> found;
  std::error_code error;
  for (std::filesystem::directory_iterator it(i_folder, error), end;
       !error && it != end; it.increment(error)) {
    std::error_code kind;
    const bool isFolder =
        it->is_directory(kind) && !kind &&
        std::filesystem::exists(it->path() / MANIFEST_NAME, kind);
    if (isFolder ||
        (it->is_regular_file(kind) && !kind && isPack(it->path()))) {
      found.push_back(it->path());
    }
  }
  std::ranges::sort(found);
  return found;
}

// The manifest that names a plugin that has none: its file name.
Manifest namedBy(const std::filesystem::path& i_path) {
  Manifest named;
  named.name = i_path.stem().string();
  named.title = named.name;
  return named;
}

// The manifest of a plugin folder, or the manifest that names the folder and
// why the plugin cannot start.
std::expected<Manifest, std::pair<Manifest, base::Error>> readManifest(
    const std::filesystem::path& i_folder) {
  const Manifest named = namedBy(i_folder);
  std::ifstream stream(i_folder / MANIFEST_NAME, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(stream),
                         std::istreambuf_iterator<char>()};
  if (!stream && text.empty()) {
    return std::unexpected(std::pair{
        named,
        base::Error{base::ERROR_CODE_IO, "plugin.toml could not be read"}});
  }
  auto manifest = ManifestParser::parse(text);
  if (!manifest) {
    return std::unexpected(std::pair{named, manifest.error()});
  }
  return *manifest;
}

}  // namespace

PluginHost::PluginHost(std::vector<std::filesystem::path> i_folders,
                       const Limits& i_limits,
                       std::unique_ptr<AssetSource> i_assets,
                       kvstorage::Store* const o_store, HostFolders i_own)
    : m_folders(std::move(i_folders)),
      m_own(std::move(i_own)),
      m_limits(i_limits),
      m_assets(i_assets ? std::move(i_assets)
                        : std::make_unique<FolderAssetSource>()),
      m_store(o_store),
      m_options(o_store != nullptr
                    ? std::unique_ptr<OptionStore>(
                          std::make_unique<KvOptionStore>(*o_store))
                    : std::make_unique<MemoryOptionStore>()),
      m_storage(
          o_store != nullptr
              ? std::unique_ptr<OptionStore>(std::make_unique<KvOptionStore>(
                    *o_store, KvOptionStore::STORAGE_PREFIX))
              : std::make_unique<MemoryOptionStore>()) {
  m_sources.at(HELPER_SOURCE_ADB).value =
      ConnectionSettings::readSource(o_store);
  loadAll();
}

void PluginHost::setAdbDeviceChannel(AdbDeviceChannel* const o_channel) {
  m_channels.adb = o_channel;
}

void PluginHost::setScrcpyChannel(const MirrorSlot i_slot,
                                  ScrcpyChannel* const o_channel) {
  m_channels.scrcpy.at(i_slot) = o_channel;
}

void PluginHost::setLogAccess(LogAccess* const o_log) {
  m_channels.log = o_log;
}

void PluginHost::setConfigAccess(ConfigAccess* const o_config) {
  m_channels.config = o_config;
}

void PluginHost::setFilePicker(FilePicker* const o_files) {
  m_channels.files = o_files;
}

void PluginHost::setTempFiles(TempFiles* const o_files) {
  m_channels.temp = o_files;
}

void PluginHost::setLogSources(LogSources* const o_sources) {
  m_channels.sources = o_sources;
}

void PluginHost::logSourceClosed(const LogSourceClosed& i_closed) {
  for (const auto& plugin : m_plugins) {
    if (plugin->logSourceClosed(i_closed)) {
      return;
    }
  }
}

bool PluginHost::startLogSave(const LogSaveStart& i_start) {
  return std::ranges::any_of(m_plugins, [&i_start](const auto& i_plugin) {
    return i_plugin->startLogSave(i_start);
  });
}

void PluginHost::setSystemAccess(SystemAccess* const o_system) {
  m_channels.system = o_system;
}

bool PluginHost::listensConfig() const {
  return std::ranges::any_of(m_plugins, [](const auto& i_plugin) {
    return i_plugin->listensConfig();
  });
}

bool PluginHost::needsConfigText() const {
  return std::ranges::any_of(m_plugins, [](const auto& i_plugin) {
    return i_plugin->needsConfigText();
  });
}

void PluginHost::seeConfig(const std::string_view i_text) {
  for (const auto& plugin : m_plugins) {
    plugin->seeConfig(i_text);
  }
}

void PluginHost::configChanged(const std::string_view i_text) {
  for (const auto& plugin : m_plugins) {
    plugin->configChanged(i_text);
  }
}

void PluginHost::finishApply(const ApplyDone& i_done) {
  for (const auto& plugin : m_plugins) {
    if (plugin->finishApply(i_done)) {
      return;
    }
  }
}

AdbDeviceChannel* PluginHost::adbDeviceChannel() const {
  return m_channels.adb;
}

ScrcpyChannel* PluginHost::scrcpyChannel(const MirrorSlot i_slot) const {
  return m_channels.scrcpy.at(i_slot);
}

void PluginHost::setProcessHelpers(ProcessHelpers* const o_helpers) {
  m_helpers.processes = o_helpers;
  // Before any connection: none goes to this machine while a remote source is
  // picked.
  if (o_helpers != nullptr && isRemote()) {
    o_helpers->useAdb(true);
  }
}

std::vector<HelperSourceChoice> PluginHost::sources(
    const HelperSource i_kind) const {
  std::vector<HelperSourceChoice> sources;
  for (const auto& plugin : m_plugins) {
    if (plugin->isOff() || plugin->error()) {
      continue;
    }
    for (const HelperSourceSpec& spec :
         plugin->registry().helperSources.at(i_kind)) {
      const std::string prefix = plugin->manifest().name + "/";
      sources.push_back(
          {.value = prefix + spec.id,
           .title = spec.title,
           .adbSource = spec.adbSource.empty() ? "" : prefix + spec.adbSource});
    }
  }
  return sources;
}

void PluginHost::changeSource(const HelperSource i_kind,
                              const std::string_view i_source) {
  for (const auto& plugin : m_plugins) {
    plugin->disconnectSource(i_kind);
  }
  m_sources.at(i_kind) = {.value = std::string(i_source), .started = false};
}

void PluginHost::setAdbSource(const std::string_view i_source) {
  if (i_source == adbSource()) {
    return;
  }
  changeSource(HELPER_SOURCE_ADB, i_source);
  if (m_store != nullptr) {
    ConnectionSettings::writeSource(*m_store, i_source);
  }
  if (m_helpers.processes != nullptr) {
    m_helpers.processes->useAdb(isRemote());
  }
}

void PluginHost::setMirrorSource(const std::string_view i_source) {
  if (i_source == m_sources.at(HELPER_SOURCE_MIRROR).value) {
    return;
  }
  // First, so that the mirrors hear of a change and not of a lost helper.
  if (m_helpers.processes != nullptr) {
    m_helpers.processes->dropMirrors();
  }
  changeSource(HELPER_SOURCE_MIRROR, i_source);
}

void PluginHost::setAdbSourceOfMirror() {
  const auto offered = sources(HELPER_SOURCE_MIRROR);
  const auto mirror =
      std::ranges::find(offered, m_sources.at(HELPER_SOURCE_MIRROR).value,
                        &HelperSourceChoice::value);
  if (mirror != offered.end() && !mirror->adbSource.empty()) {
    setAdbSource(mirror->adbSource);
  }
}

bool PluginHost::isSourceLost(const HelperSource i_kind) const {
  if (std::ranges::any_of(m_plugins, [i_kind](const auto& i_plugin) {
        return i_plugin->servesSource(i_kind);
      })) {
    return false;
  }
  const LuaPlugin* const source = sourcePlugin(i_kind);
  return source == nullptr ||
         (m_sources.at(i_kind).started && !source->connectsSource(i_kind));
}

std::optional<std::string> PluginHost::mirrorFault() const {
  if (!isSourceLost(HELPER_SOURCE_MIRROR)) {
    return std::nullopt;
  }
  const std::string& source = m_sources.at(HELPER_SOURCE_MIRROR).value;
  const auto offered = sources(HELPER_SOURCE_MIRROR);
  return std::ranges::find(offered, source, &HelperSourceChoice::value) ==
                 offered.end()
             ? "The mirror source is missing."
             : "The helper of the mirror source does not run. The log of its "
               "plugin can say why.";
}

AdbLink PluginHost::adbLink() const {
  if (!isRemote()) {
    return ADB_LINK_LOCAL;
  }
  if (isSourceLost(HELPER_SOURCE_ADB)) {
    return ADB_LINK_FAILED;
  }
  const bool connected = std::ranges::any_of(
      m_plugins, [](const auto& i_plugin) { return i_plugin->adbConnected(); });
  return connected ? ADB_LINK_ON : ADB_LINK_LOADING;
}

bool PluginHost::isRemote() const {
  return adbSource() != ConnectionSettings::LOCAL;
}

void PluginHost::startSources() {
  if (m_helpers.processes == nullptr) {
    return;
  }
  for (uint8_t each = 0U; each < HELPER_SOURCE_MAX; ++each) {
    const auto kind = static_cast<HelperSource>(each);
    Source& source = m_sources.at(kind);
    LuaPlugin* const plugin = source.started ? nullptr : sourcePlugin(kind);
    // One connect of a plugin at a time. The second one can then give the
    // helper of the first, which does not run before.
    if (plugin != nullptr && !plugin->connectsSource(HELPER_SOURCE_ADB) &&
        !plugin->connectsSource(HELPER_SOURCE_MIRROR)) {
      source.started = true;
      plugin->connectSource(
          kind,
          std::string_view(source.value).substr(source.value.find('/') + 1U));
    }
  }
}

LuaPlugin* PluginHost::sourcePlugin(const HelperSource i_kind) const {
  const std::string_view source = m_sources.at(i_kind).value;
  const size_t slash = source.find('/');
  if (slash == std::string_view::npos) {
    return nullptr;  // none of a plugin
  }
  const std::string_view name = source.substr(0U, slash);
  for (const auto& plugin : m_plugins) {
    if (plugin->manifest().name == name && !plugin->isOff() &&
        !plugin->error()) {
      return plugin.get();
    }
  }
  return nullptr;
}

void PluginHost::setWorkerHelpers(WorkerHelpers* const o_helpers) {
  m_helpers.workers = o_helpers;
}

void PluginHost::reload() {
  // The old plugins end first: their tasks end, then their Lua states go,
  // before the new ones start.
  for (const auto& plugin : m_plugins) {
    plugin->stop();
  }
  m_plugins.clear();
  m_logFieldOwners.clear();
  m_cardsRun = {};
  for (Source& source : m_sources) {
    source.started = false;
  }
  loadAll();
}

std::unique_ptr<LuaPlugin> PluginHost::loadOne(
    const std::filesystem::path& i_folder, const uint32_t i_index) {
  auto manifest = readManifest(i_folder);
  std::unique_ptr<LuaPlugin> loaded;
  if (!manifest) {
    loaded = LuaPlugin::broken(manifest.error().first, i_folder,
                               manifest.error().second);
  } else if (m_off.contains(manifest->name)) {
    loaded = LuaPlugin::off(*manifest, i_folder);
  } else {
    loaded = LuaPlugin::load(
        *manifest, i_folder, m_limits,
        {.index = i_index,
         .scenes = {&m_scenes[MIRROR_SLOT_FIRST],
                    &m_scenes[MIRROR_SLOT_SECOND]},
         .assets = m_assets.get(),
         .channels = &m_channels,
         .options = m_options.get(),
         .helpers = &m_helpers,
         .storage = m_storage.get(),
         .arguments = PluginArguments::read(m_own.arguments, manifest->name)});
  }
  IV_LOG_INFO("plugin {} from {}: {}", loaded->manifest().name,
              i_folder.string(),
              loaded->error()   ? loaded->error()->message
              : loaded->isOff() ? "off"
                                : "loaded");
  return loaded;
}

void PluginHost::setOff(const std::string_view i_name, const bool i_off) {
  const auto same = std::ranges::find_if(
      m_plugins, [i_name](const std::unique_ptr<LuaPlugin>& i_plugin) {
        return i_plugin->manifest().name == i_name;
      });
  if (same == m_plugins.end() || m_off.contains(i_name) == i_off) {
    return;
  }
  if (i_off) {
    m_off.emplace(i_name);
  } else {
    m_off.erase(m_off.find(i_name));
  }
  if (m_store != nullptr) {
    PluginListSettings::writeOff(*m_store, m_off);
  }
  // The old one goes first, so that its shapes go before the new one draws.
  const std::filesystem::path folder = (*same)->folder();
  const auto index = static_cast<uint32_t>(same - m_plugins.begin());
  (*same)->stop();
  same->reset();
  *same = loadOne(folder, index);
  for (Source& source : m_sources) {
    if (source.value.starts_with(std::string(i_name) + "/")) {
      source.started = false;
    }
  }
  LuaPlugin& plugin = **same;
  for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
    if (m_cardsRun.at(each)) {
      plugin.startCard(static_cast<MirrorSlot>(each));
    }
  }
  for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
    const ScreenInfo& display = m_displays.at(each);
    if (display.width != 0U && display.height != 0U) {
      plugin.resized(static_cast<MirrorSlot>(each), display);
    }
  }
  ++m_generation;
}

void PluginHost::loadAll() {
  // With no store, the list lives in memory, across reloads.
  if (m_store != nullptr) {
    m_off = PluginListSettings::readOff(m_store);
  }
  for (const std::filesystem::path& folder : m_folders) {
    for (const std::filesystem::path& found : pluginsIn(folder)) {
      std::filesystem::path plugin = found;
      std::optional<base::Error> packError;
      if (isPack(found)) {
        auto unpacked =
            m_own.packs.empty()
                ? std::expected<std::filesystem::path, base::Error>(
                      std::unexpected(base::Error{
                          base::ERROR_CODE_IO, "this window loads no packs"}))
                : PackUnpacker::unpack(found, m_own.packs);
        if (unpacked) {
          plugin = std::move(*unpacked);
        } else {
          packError = std::move(unpacked.error());
        }
      }
      const auto manifest = readManifest(plugin);
      const std::string name = packError  ? namedBy(found).name
                               : manifest ? manifest->name
                                          : manifest.error().first.name;
      const auto same = std::ranges::find_if(
          m_plugins, [&name](const std::unique_ptr<LuaPlugin>& i_other) {
            return i_other->manifest().name == name;
          });
      // A plugin that replaces one takes its place. The old one goes first,
      // so that its shapes go before the new one draws.
      const auto index = static_cast<uint32_t>(same - m_plugins.begin());
      if (same != m_plugins.end()) {
        same->reset();
      } else {
        m_plugins.emplace_back();
        resizeScenes();
      }
      if (packError) {
        IV_LOG_INFO("plugin pack {}: {}", found.string(), packError->message);
        m_plugins[index] =
            LuaPlugin::broken(namedBy(found), found, std::move(*packError));
      } else {
        m_plugins[index] = loadOne(plugin, index);
      }
    }
  }
  resizeScenes();
  ++m_generation;
}

void PluginHost::resizeScenes() {
  for (OverlayScene& scene : m_scenes) {
    scene.resize(m_plugins.size());
  }
}

bool PluginHost::pointer(const MirrorSlot i_slot, const PointerEvent& i_event,
                         const float i_shortest) {
  OverlayScene& scene = m_scenes.at(i_slot);
  if (!scene.shown()) {
    scene.pointer(i_event, i_shortest);  // to know where a gesture is
    return false;
  }
  if (scene.pointer(i_event, i_shortest)) {
    return true;
  }
  for (const auto& plugin : m_plugins) {
    plugin->watch(i_slot, i_event);
  }
  return false;
}

OverlayScene& PluginHost::scene(const MirrorSlot i_slot) {
  return m_scenes.at(i_slot);
}

const OverlayScene& PluginHost::scene(const MirrorSlot i_slot) const {
  return m_scenes.at(i_slot);
}

std::span<const std::unique_ptr<LuaPlugin>> PluginHost::plugins() const {
  return m_plugins;
}

uint64_t PluginHost::generation() const { return m_generation; }

void PluginHost::setLogContext(LogContext i_context) {
  m_logContext = std::move(i_context);
  ++m_logVersion;
}

bool PluginHost::paintsLines() const {
  return std::ranges::any_of(m_plugins, [](const auto& i_plugin) {
    return !i_plugin->isOff() && !i_plugin->error() &&
           i_plugin->registry().logPainter.has_value();
  });
}

bool PluginHost::paintsQuery() const {
  return std::ranges::any_of(m_plugins, [](const auto& i_plugin) {
    return !i_plugin->isOff() && !i_plugin->error() &&
           i_plugin->registry().logQueryPainter.has_value();
  });
}

void PluginHost::paintLine(const LogLineView& i_line, const LogPanel i_panel,
                           std::vector<LogPaint>& o_paints) {
  for (const auto& plugin : m_plugins) {
    plugin->paintLine(m_logContext, m_logVersion, i_line, i_panel, o_paints);
  }
}

void PluginHost::paintQuery(std::vector<LogPaint>& o_paints) {
  for (const auto& plugin : m_plugins) {
    plugin->paintQuery(m_logContext, m_logVersion, o_paints);
  }
}

void PluginHost::finishScan(LogScanDone i_done) {
  for (const auto& plugin : m_plugins) {
    if (plugin->finishScan(i_done)) {
      return;
    }
  }
}

void PluginHost::seeLogField(const std::optional<LogFieldText>& i_field) {
  // Plugins that loaded again have not heard of the field.
  if (i_field == m_logField && m_logFieldSeen == m_generation) {
    return;
  }
  m_logField = i_field;
  m_logFieldSeen = m_generation;
  for (const auto& plugin : m_plugins) {
    if (i_field) {
      plugin->editLogField(*i_field);
    } else {
      plugin->leaveLogField();
    }
  }
}

const LogFieldRows& PluginHost::logFieldRows() {
  m_logFieldRows = {};
  m_logFieldOwners.clear();
  for (size_t at = 0U; at < m_plugins.size(); ++at) {
    const LogFieldRows& rows = m_plugins[at]->logFieldRows();
    for (size_t group = 0U; group < rows.groups.size(); ++group) {
      const LogFieldGroup& from = rows.groups[group];
      const size_t count = std::min(
          from.rows.size(), LogFieldRows::MOST - m_logFieldOwners.size());
      if (count == 0U) {
        continue;
      }
      LogFieldGroup& to = m_logFieldRows.groups.emplace_back();
      to.heading = from.heading;
      for (size_t row = 0U; row < count; ++row) {
        to.rows.push_back(from.rows[row]);
        m_logFieldOwners.push_back({at, group, row});
      }
    }
    if (!rows.note.empty()) {
      m_logFieldRows.note += m_logFieldRows.note.empty() ? "" : "  ";
      m_logFieldRows.note += rows.note;
    }
  }
  return m_logFieldRows;
}

bool PluginHost::holdsLogField() const {
  return std::ranges::any_of(m_plugins, [](const auto& i_plugin) {
    return i_plugin->holdsLogField();
  });
}

void PluginHost::pickLogField(const size_t i_row) {
  if (i_row < m_logFieldOwners.size()) {
    const RowOwner owner = m_logFieldOwners[i_row];
    m_plugins[owner.plugin]->pickLogField(owner.group, owner.row);
  }
}

std::optional<LogFieldEdit> PluginHost::takeLogFieldEdit() {
  for (const auto& plugin : m_plugins) {
    if (auto edit = plugin->takeLogFieldEdit()) {
      return edit;
    }
  }
  return std::nullopt;
}

uint64_t PluginHost::paintRevision() const {
  // The epochs only rise within one load of the plugins, and the generation
  // counts the loads.
  uint64_t epochs = 0U;
  for (const auto& plugin : m_plugins) {
    epochs += plugin->paintEpoch();
  }
  return (m_generation << 32U) + epochs;
}

void PluginHost::followMirrors() {
  for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
    const auto slot = static_cast<MirrorSlot>(each);
    const ScrcpyChannel* const channel = m_channels.scrcpy.at(slot);
    const bool runs = channel != nullptr && channel->ready();
    if (runs == m_cardsRun.at(slot)) {
      continue;
    }
    m_cardsRun.at(slot) = runs;
    if (!runs) {
      // The shapes were of the picture that went.
      m_scenes.at(slot).endCapture(CAPTURE_END_NO_DEVICE);
      m_scenes.at(slot).clearAll();
    }
    for (const auto& plugin : m_plugins) {
      if (runs) {
        plugin->startCard(slot);
      } else {
        plugin->stopCard(slot);
      }
    }
  }
}

void PluginHost::tick() {
  startSources();
  followMirrors();
  // A new display size of a mirror: the shapes of all plugins on its overlay
  // go, and each plugin hears of it. The same size after a new mirror changes
  // nothing.
  for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
    const auto slot = static_cast<MirrorSlot>(each);
    const ScrcpyChannel* const channel = m_channels.scrcpy.at(slot);
    const ScreenInfo display = channel != nullptr && channel->ready()
                                   ? channel->display()
                                   : ScreenInfo{};
    if (display.width == 0U || display.height == 0U ||
        display == m_displays.at(slot)) {
      continue;
    }
    m_displays.at(slot) = display;
    m_scenes.at(slot).clearAll();
    for (const auto& plugin : m_plugins) {
      plugin->resized(slot, display);
    }
  }
  // An answer that no plugin waits for, as its plugin was reloaded, is
  // dropped.
  if (m_channels.adb != nullptr) {
    for (const ExecDone& done : m_channels.adb->takeExecDone()) {
      for (const auto& plugin : m_plugins) {
        if (plugin->finishExec(done)) {
          break;
        }
      }
    }
  }
  if (m_plugins.empty()) {
    return;
  }
  const TimePoint budgetEnd = now() + FRAME_BUDGET;
  const size_t count = m_plugins.size();
  const size_t turn = m_turn % count;
  m_turn = turn + 1U;
  for (size_t step = 0U; step < count; ++step) {
    m_plugins[(turn + step) % count]->tick(budgetEnd);
  }
  // A connect that ended now lets the next one of its plugin start. Not at the
  // next tick, as no frame has to come.
  startSources();
}

std::optional<std::chrono::milliseconds> PluginHost::nextWake() const {
  std::optional<TimePoint> nearest;
  for (const auto& plugin : m_plugins) {
    const std::optional<TimePoint> wake = plugin->nextWake();
    if (wake && (!nearest || *wake < *nearest)) {
      nearest = wake;
    }
  }
  if (!nearest) {
    return std::nullopt;
  }
  const auto left =
      std::chrono::ceil<std::chrono::milliseconds>(*nearest - now());
  return std::max(left, std::chrono::milliseconds{0});
}

TimePoint PluginHost::now() const {
  return m_limits.clock ? m_limits.clock() : std::chrono::steady_clock::now();
}

}  // namespace iv::plugin
