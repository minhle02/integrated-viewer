include(Catch)

# For the helpers in tests/support.
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# One executable per module, linking only that module, so a test cannot lean on
# a layer the module itself cannot see.
function(iv_add_test name)
  cmake_parse_arguments(ARG "" "" "SOURCES;DEPS" ${ARGN})
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE ${ARG_DEPS} Catch2::Catch2WithMain iv_warnings)
  # In a browser build the tests run under Node. main() runs on a thread of its
  # own, so that the main thread can answer reads and start threads, and files
  # are the real ones.
  if(EMSCRIPTEN)
    target_link_options(${name} PRIVATE
      -sPROXY_TO_PTHREAD -sEXIT_RUNTIME -sNODERAWFS -sPTHREAD_POOL_SIZE=8)
  endif()
  catch_discover_tests(${name})
endfunction()

iv_add_test(iv_adb_tests
  SOURCES
    adb/DeviceListDecoderTest.cpp
    adb/FeatureListTest.cpp
    adb/HandshakeTest.cpp
    adb/ShellPacketTest.cpp
    adb/StreamUpdateTest.cpp
    adb/SyncPushTest.cpp
  DEPS iv_adb)

iv_add_test(iv_base_tests
  SOURCES
    base/CondVarWaiterTest.cpp
    base/FuzzyMatchTest.cpp
    base/LooperTest.cpp
    base/LooperThreadTest.cpp
    base/PathTextTest.cpp
    base/UniqueNameTest.cpp
  DEPS iv_base)

iv_add_test(iv_device_tests
  SOURCES
    device/AdbDeviceServiceTest.cpp
    device/DeviceWatchUpdateTest.cpp
  DEPS iv_device)

if(IV_BUILD_UI)
  iv_add_test(iv_apps_common_tests
    SOURCES apps/CaptureDeletionTest.cpp apps/CaptureListingTest.cpp
            apps/CaptureVolumeTest.cpp apps/ForkStartTest.cpp
            apps/HandOverTest.cpp apps/ThemeSettingsTest.cpp
            apps/WindowTaskTest.cpp apps/WindowTitleTest.cpp
    DEPS iv_apps_common)
  # The fake backend of the store's tests, and the fakes of the engine's tests:
  # a store of strings, and a pool.
  target_include_directories(iv_apps_common_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/kvstorage"
    "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")
endif()

iv_add_test(iv_kvstorage_tests
  SOURCES
    kvstorage/DocumentCodecTest.cpp
    kvstorage/NamesTest.cpp
    kvstorage/StoreTest.cpp
    kvstorage/TomlCodecTest.cpp
  DEPS iv_kvstorage)

iv_add_test(iv_config_app_tests
  SOURCES
    config/app/ApplyTest.cpp
    config/app/ImportTest.cpp
  DEPS iv_config_app)
target_include_directories(iv_config_app_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/kvstorage")

iv_add_test(iv_options_tests
  SOURCES
    options/OptionCatalogTest.cpp
    options/OptionRulesTest.cpp
    options/OptionSearchTest.cpp
  DEPS iv_options)

# The page of a webview keeps its settings through the extension. The backend
# has no code of a browser, so it is tested as it is.
iv_add_test(iv_webview_tests
  SOURCES
    webview/RelayKvBackendTest.cpp
    ${PROJECT_SOURCE_DIR}/apps/logcat-webview/RelayKvBackend.cpp
  DEPS iv_kvstorage)
target_include_directories(iv_webview_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/apps/logcat-webview)

iv_add_test(iv_io_tests
  SOURCES io/RouterTest.cpp
  DEPS iv_io)

iv_add_test(iv_mvu_tests
  SOURCES
    mvu/ComposeTest.cpp
    mvu/RuntimeTest.cpp
  DEPS iv_mvu)

iv_add_test(iv_platform_tests
  SOURCES
    platform/ConcatToTempTest.cpp
    platform/DiskTempFileStoreTest.cpp
    platform/RoutedFileSystemTest.cpp
    platform/StdFileSystemTest.cpp
    platform/ThreadPoolTest.cpp
    platform/TunnelReactorTest.cpp
  DEPS iv_platform)
if(UNIX)
  target_sources(iv_platform_tests PRIVATE platform/MappedFileTest.cpp)
endif()
if(NOT EMSCRIPTEN)
  target_sources(iv_platform_tests PRIVATE platform/DiskCacheStoreTest.cpp
    platform/DiskFolderStoreTest.cpp
    platform/DiskFoldersTest.cpp
    platform/DiskKvBackendTest.cpp
    platform/FileConcatTest.cpp)
endif()
# The decoder of the scrcpy viewer, with the library that Cisco builds.
if(TARGET iv_openh264 AND UNIX)
  target_sources(iv_platform_tests PRIVATE platform/OpenH264SinkTest.cpp)
  target_link_libraries(iv_platform_tests PRIVATE iv_openh264)
  target_compile_definitions(iv_platform_tests PRIVATE
    IV_OPENH264_LIBRARY="${IV_OPENH264_LIBRARY}")
endif()
if(UNIX AND NOT EMSCRIPTEN)
  target_sources(iv_platform_tests PRIVATE
    platform/PollReactorProcessTest.cpp
    platform/PollReactorTest.cpp
    platform/ThreadLoopTest.cpp
    platform/ProcessServerLauncherTest.cpp
    platform/ProcessStarterTest.cpp
    platform/StdioPipesTest.cpp)
endif()
# What a child gets of the program on Windows: with the internal header of the
# processes, which only this test sees.
if(WIN32)
  target_sources(iv_platform_tests PRIVATE platform/PollProcessesWindowsTest.cpp)
  target_include_directories(iv_platform_tests
    PRIVATE ${PROJECT_SOURCE_DIR}/modules/platform/src)
endif()
# Adds a JavaScript library of the web tests to what the test links.
function(iv_add_test_js_library name file)
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/${file}")
  target_link_options(${name} PRIVATE "SHELL:--js-library \"${path}\"")
  set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${path}")
endfunction()
if(EMSCRIPTEN)
  target_sources(iv_platform_tests PRIVATE
    platform/web/BrowserAssetTest.cpp
    platform/web/BrowserFileSystemTest.cpp
    platform/web/BrowserKvBackendTest.cpp
    platform/web/BrowserLoopTest.cpp
    platform/web/BrowserNavTest.cpp
    platform/web/BrowserOverlayTest.cpp
    platform/web/BrowserVideoTest.cpp
    platform/web/BrowserWorkerTest.cpp
    platform/web/OpfsCacheStoreTest.cpp
    platform/web/OpfsFolderStoreTest.cpp
    platform/web/OpfsTempFileStoreTest.cpp
    platform/web/PageTitleTest.cpp)
  iv_add_test_js_library(iv_platform_tests BrowserTestFiles.js)
  iv_add_test_js_library(iv_platform_tests FakeAdbHost.js)
  iv_add_test_js_library(iv_platform_tests FakeFetch.js)
  iv_add_test_js_library(iv_platform_tests FakeLocalStorage.js)
  iv_add_test_js_library(iv_platform_tests FakeOpfs.js)
  iv_add_test_js_library(iv_platform_tests FakeVideo.js)
  iv_add_test_js_library(iv_platform_tests FakeWorker.js)
  # The page's own script for the rail's buttons, as the page has it.
  set(nav_buttons "${PROJECT_SOURCE_DIR}/apps/web-common/NavButtons.js")
  target_link_options(iv_platform_tests PRIVATE
    "SHELL:--pre-js \"${nav_buttons}\"")
  set_property(TARGET iv_platform_tests APPEND PROPERTY
    LINK_DEPENDS "${nav_buttons}")
endif()

iv_add_test(iv_logcat_core_tests
  SOURCES
    logcat/core/FilterEvaluatorTest.cpp
    logcat/core/FilterMarkerTest.cpp
    logcat/core/LineAssemblerTest.cpp
    logcat/core/LineBitsTest.cpp
    logcat/core/LineIndexTest.cpp
    logcat/core/LiteralMatcherTest.cpp
    logcat/core/LogcatLineTest.cpp
    logcat/core/LogLineParserTest.cpp
    logcat/core/PatternPlanTest.cpp
    logcat/core/LogLineReconstructorTest.cpp
    logcat/core/RegexGroupsTest.cpp
    logcat/core/TextFinderTest.cpp
    logcat/core/TimeLimitsTest.cpp
    logcat/core/TextMatcherTest.cpp
  DEPS iv_logcat_core)

iv_add_test(iv_scrcpy_core_tests
  SOURCES
    scrcpy/core/ControlCodecTest.cpp
    scrcpy/core/DisplayListTest.cpp
    scrcpy/core/FingerLineTest.cpp
    scrcpy/core/LetterboxTest.cpp
    scrcpy/core/PacketReaderTest.cpp
    scrcpy/core/SpsReaderTest.cpp
    scrcpy/core/StreamIntroTest.cpp
  DEPS iv_scrcpy_core)

iv_add_test(iv_scrcpy_app_tests
  SOURCES
    scrcpy/app/MirrorScrcpyChannelTest.cpp
    scrcpy/app/MirrorUpdateTest.cpp
  DEPS iv_scrcpy_app)

iv_add_test(iv_scrcpy_mirror_tests
  SOURCES
    scrcpy/mirror/DecodeQueueTest.cpp
    scrcpy/mirror/MirrorHubUpdateTest.cpp
    scrcpy/mirror/MirrorServiceTest.cpp
    scrcpy/mirror/MirrorSwitchTest.cpp
  DEPS iv_scrcpy_mirror)

# The shared mirror on desktop, where the test is the helper.
if(NOT EMSCRIPTEN)
  iv_add_test(iv_scrcpy_shared_tests
    SOURCES
      scrcpy/shared/HelperMessagesTest.cpp
      scrcpy/shared/SharedMirrorTest.cpp
    DEPS iv_scrcpy_shared iv_mirror_schema)
  target_compile_definitions(iv_scrcpy_shared_tests PRIVATE
    IV_SAMPLE_INPUTS="${CMAKE_CURRENT_SOURCE_DIR}/scrcpy/shared/inputs.jsonl")
endif()

# The shared mirror of the page, with a fake host and the fake browser of the
# video tests. The samples of the inputs are for each kind of shared mirror.
if(EMSCRIPTEN)
  iv_add_test(iv_scrcpy_web_tests
    SOURCES scrcpy/web/BrowserSharedMirrorTest.cpp
    DEPS iv_scrcpy_web)
  iv_add_test_js_library(iv_scrcpy_web_tests FakeVideo.js)
  target_compile_definitions(iv_scrcpy_web_tests PRIVATE
    IV_SAMPLE_INPUTS="${CMAKE_CURRENT_SOURCE_DIR}/scrcpy/shared/inputs.jsonl")
endif()

iv_add_test(iv_adb_device_jobs_tests
  SOURCES
    adb-device-jobs/AdbDeviceJobsClientTest.cpp
    adb-device-jobs/AdbDeviceJobsUpdateTest.cpp
    adb-device-jobs/JobStreamTest.cpp
  DEPS iv_adb_device_jobs)

# The helpers of the plugins as processes: on desktop only.
if(NOT EMSCRIPTEN)
  iv_add_test(iv_plugin_helper_tests
    SOURCES
      plugin/helper/HelperHubTest.cpp
      plugin/helper/HelperProcessRunTest.cpp
      plugin/helper/HelperProcessesUpdateTest.cpp
    DEPS iv_plugin_helper iv_platform)
  # With a plugin in Lua: only where the Lua module is built.
  if(TARGET iv_plugin_lua)
    target_sources(iv_plugin_helper_tests PRIVATE
      plugin/helper/HelperProcessLuaTest.cpp)
    target_link_libraries(iv_plugin_helper_tests PRIVATE iv_plugin_lua)
    target_include_directories(iv_plugin_helper_tests PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
  endif()
endif()

iv_add_test(iv_logcat_api_tests
  SOURCES
    logcat/api/RequestCheckTest.cpp
  DEPS iv_logcat_api)

iv_add_test(iv_logcat_wire_tests
  SOURCES
    logcat/wire/StreamWireTest.cpp
    logcat/wire/WireTest.cpp
  DEPS iv_logcat_wire)

# The client's tests make intents and read state with the view schema's code.
get_property(IV_VIEW_GENERATED GLOBAL PROPERTY IV_VIEW_GENERATED)
iv_add_test(iv_logcat_client_tests
  SOURCES
    logcat/client/AppClientTest.cpp
    logcat/client/TableControlTest.cpp
  DEPS iv_logcat_client iv_logcat_wire iv_flatbuffers)
add_dependencies(iv_logcat_client_tests iv_view_schema)
target_include_directories(iv_logcat_client_tests SYSTEM
  PRIVATE ${IV_VIEW_GENERATED})
# The fake backend of the store's tests.
target_include_directories(iv_logcat_client_tests
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# For the values of the frames' kinds only.
target_include_directories(iv_logcat_client_tests
  PRIVATE ${PROJECT_SOURCE_DIR}/modules/host/include)

iv_add_test(iv_bridge_rpc_tests
  SOURCES
    bridge/RemoteStreamerTest.cpp
    bridge/RpcBridgeTest.cpp
  DEPS iv_bridge_rpc)

iv_add_test(iv_bridge_switch_tests
  SOURCES bridge/EngineSwitchTest.cpp
  DEPS iv_bridge_switch)

iv_add_test(iv_logcat_engine_tests
  SOURCES
    logcat/engine/BlockListTest.cpp
    logcat/engine/BlockProcessorTest.cpp
    logcat/engine/BlockReaderTest.cpp
    logcat/engine/ColumnEvaluatorTest.cpp
    logcat/engine/cache/BlockCodecTest.cpp
    logcat/engine/cache/ColumnBlockTest.cpp
    logcat/engine/cache/FileCacheTest.cpp
    logcat/engine/cache/JournalTest.cpp
    logcat/engine/cache/JournalWatcherTest.cpp
    logcat/engine/cache/PlanSourceTest.cpp
    logcat/engine/cache/SessionCacheTest.cpp
    logcat/engine/CaptureReaderTest.cpp
    logcat/engine/CaptureTailTest.cpp
    logcat/engine/EventOutboxTest.cpp
    logcat/engine/InputManagerTest.cpp
    logcat/engine/RowMapTest.cpp
    logcat/engine/RowReaderTest.cpp
    logcat/engine/RowViewTest.cpp
    logcat/engine/SessionFetchTest.cpp
    logcat/engine/SessionFilterTest.cpp
    logcat/engine/SessionScanTest.cpp
    logcat/engine/SessionTimeTest.cpp
    logcat/engine/SessionSearchTest.cpp
    logcat/engine/SessionStreamTest.cpp
    logcat/engine/SessionTest.cpp
    logcat/engine/ThreadedEngineTest.cpp
  DEPS iv_logcat_engine)
# The only target besides the engine that sees its internal headers.
target_include_directories(iv_logcat_engine_tests
  PRIVATE ${PROJECT_SOURCE_DIR}/modules/logcat/engine/src)

iv_add_test(iv_logcat_capture_tests
  SOURCES
    logcat/capture/CaptureServiceTest.cpp
    logcat/capture/IngestUpdateTest.cpp
    logcat/capture/JoinFinderTest.cpp
  DEPS iv_logcat_capture iv_platform)
# For the bytes in memory that the fake devices' files are read as.
target_include_directories(iv_logcat_capture_tests
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")

# What the web page does for SDL: in a fake page, with the page's own script.
if(EMSCRIPTEN)
  iv_add_test(iv_web_page_tests
    SOURCES web/CanvasScaleTest.cpp
    DEPS SDL3::SDL3)
  set(fake_page "${CMAKE_CURRENT_SOURCE_DIR}/web/FakePage.js")
  set(canvas_fix "${PROJECT_SOURCE_DIR}/apps/web-common/CanvasScaleFix.js")
  target_link_options(iv_web_page_tests PRIVATE
    "SHELL:--js-library \"${fake_page}\""
    "SHELL:--pre-js \"${canvas_fix}\"")
  set_property(TARGET iv_web_page_tests APPEND PROPERTY
    LINK_DEPENDS "${fake_page}" "${canvas_fix}")
endif()

# The decoder of the .xz files that the web pages fetch: the page's own
# XzDecoder.js, as the build writes it, on files packed as the build packs them.
if(TARGET iv_xz_decoder)
  set(xz_decoder_folder "${PROJECT_BINARY_DIR}/apps/web-common")
  add_test(NAME web_xz_decoder
    COMMAND ${CMAKE_COMMAND} "-DNODE=${CMAKE_CROSSCOMPILING_EMULATOR}"
      "-DTEST=${CMAKE_CURRENT_SOURCE_DIR}/web/XzDecoderTest.mjs"
      "-DDECODER=${xz_decoder_folder}/XzDecoder.js"
      "-DMODULE=${xz_decoder_folder}/XzDecoder.wasm"
      "-DDATA=${PROJECT_SOURCE_DIR}/assets/fonts/Inter-Regular.ttf"
      "-DPACK=${PROJECT_SOURCE_DIR}/cmake/XzPack.cmake"
      "-DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/xz-decoder"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/web/XzDecoderTest.cmake")
endif()

# The drops on a web page: the script of the platform, in a fake page.
if(EMSCRIPTEN)
  add_test(NAME web_file_drop
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
      "${CMAKE_CURRENT_SOURCE_DIR}/web/BrowserFileDropTest.mjs"
      "${PROJECT_SOURCE_DIR}/modules/platform/src/web/BrowserFileDrop.js")
endif()

# The hashed names of the web pages' files: CMake scripts only, so they run in
# every build.
add_test(NAME web_stage
  COMMAND ${CMAKE_COMMAND} "-DSTAGE=${PROJECT_SOURCE_DIR}/cmake/WebStage.cmake"
    "-DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/web-stage"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/web/WebStageTest.cmake")
add_test(NAME web_prune
  COMMAND ${CMAKE_COMMAND} "-DPRUNE=${PROJECT_SOURCE_DIR}/cmake/WebPrune.cmake"
    "-DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/web-prune"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/web/WebPruneTest.cmake")

# The host's side of a remote engine: for a server, not the browser.
if(NOT EMSCRIPTEN)
  iv_add_test(iv_host_tests
    SOURCES
      host/FrameLogHandlerTest.cpp
      host/FrameReaderTest.cpp
      host/FrameWriterTest.cpp
      host/GoldenFramesTest.cpp
      host/HostEngineTest.cpp
      host/HostProgramTest.cpp
      host/LogWireTest.cpp
      host/ProgressPacerTest.cpp
      host/ReadLoopTest.cpp
      host/VirtualFileSystemTest.cpp
      host/VirtualFileWireTest.cpp
      host/VolumeCacheStoreTest.cpp
    DEPS iv_host)
  target_compile_definitions(iv_host_tests
    PRIVATE IV_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  # The fake devices and the bytes in memory that they use.
  target_include_directories(iv_host_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/logcat/capture"
    "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")
endif()

# The engine program: its arguments, and the program itself as a process.
if(NOT EMSCRIPTEN)
  iv_add_test(iv_engine_arguments_tests
    SOURCES engine/HostArgumentsTest.cpp
    DEPS iv_engine_arguments)
  if(UNIX)
    iv_add_test(iv_engine_program_tests
      SOURCES engine/EngineProgramTest.cpp
      DEPS iv_host)
    add_dependencies(iv_engine_program_tests iv_logcat_host)
    target_compile_definitions(iv_engine_program_tests PRIVATE
      IV_ENGINE_PROGRAM="$<TARGET_FILE:iv_logcat_host>"
      IV_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  endif()
endif()

# Across modules: the engine on its own thread, with the real platform.
iv_add_test(iv_integration_tests
  SOURCES
    integration/AppEngineTest.cpp
    integration/SessionThreadsTest.cpp
    integration/StreamThreadsTest.cpp
  DEPS iv_logcat_app iv_logcat_capture iv_bridge_local iv_platform)
target_compile_definitions(iv_integration_tests
  PRIVATE IV_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
# For the fake devices, and the store in memory that they use.
target_include_directories(iv_integration_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/logcat/capture"
  "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")
# Natively, the app's tests also run with an engine that a host runs.
if(NOT EMSCRIPTEN)
  target_link_libraries(iv_integration_tests PRIVATE
    iv_bridge_rpc iv_bridge_switch iv_host)
  target_compile_definitions(iv_integration_tests PRIVATE IV_TEST_REMOTE)
  # A view's client through the host program, with the client's fake port.
  target_sources(iv_integration_tests PRIVATE integration/ClientHostTest.cpp)
  target_link_libraries(iv_integration_tests PRIVATE iv_logcat_client
                                                     iv_flatbuffers)
  add_dependencies(iv_integration_tests iv_view_schema)
  target_include_directories(iv_integration_tests SYSTEM
    PRIVATE ${IV_VIEW_GENERATED})
  target_include_directories(iv_integration_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/logcat/client"
    "${CMAKE_CURRENT_SOURCE_DIR}/host")
endif()
if(EMSCRIPTEN)
  target_sources(iv_integration_tests PRIVATE integration/web/WebStreamTest.cpp)
  target_link_libraries(iv_integration_tests PRIVATE iv_device)
  iv_add_test_js_library(iv_integration_tests FakeAdbHost.js)
  iv_add_test_js_library(iv_integration_tests FakeOpfs.js)
endif()

iv_add_test(iv_logcat_app_tests
  SOURCES
    logcat/app/AppSettingsTest.cpp
    logcat/app/AppUpdateTest.cpp
    logcat/app/BookmarksUpdateTest.cpp
    logcat/app/CopyUpdateTest.cpp
    logcat/app/ExplorerUpdateTest.cpp
    logcat/app/FilesUpdateTest.cpp
    logcat/app/FilterRulesTest.cpp
    logcat/app/FilterSetsTest.cpp
    logcat/app/FiltersUpdateTest.cpp
    logcat/app/ForkTest.cpp
    logcat/app/HighlighterTest.cpp
    logcat/app/LogcatEffectsTest.cpp
    logcat/app/LoadBarTest.cpp
    logcat/app/LogUpdateTest.cpp
    logcat/app/RecentListTest.cpp
    logcat/app/RecentMatchTest.cpp
    logcat/app/RowListUpdateTest.cpp
    logcat/app/RowMarksTest.cpp
    logcat/app/RowStylesTest.cpp
    logcat/app/SaveUpdateTest.cpp
    logcat/app/ScanGateTest.cpp
    logcat/app/SearchPatternTest.cpp
    logcat/app/SearchUpdateTest.cpp
    logcat/app/StreamUpdateTest.cpp
    logcat/app/TimeTextTest.cpp
    logcat/app/TimeUpdateTest.cpp
    logcat/app/VolumesTest.cpp
  DEPS iv_logcat_app)
# The fake backend of the store's tests.
target_include_directories(iv_logcat_app_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}")

if(IV_BUILD_UI)
  iv_add_test(iv_terminal_core_tests
    SOURCES
      terminal/core/EmulatorTest.cpp
      terminal/core/FeedTest.cpp
      terminal/core/PaletteTest.cpp
      terminal/core/QuickCommandsTest.cpp
      terminal/core/ScrollbackTest.cpp
      terminal/core/SelectionTest.cpp
    DEPS iv_terminal_core)
  target_include_directories(iv_terminal_core_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/terminal/core")

  iv_add_test(iv_terminal_session_tests
    SOURCES
      terminal/session/ShellServiceTest.cpp
      terminal/session/ShellUpdateTest.cpp
    DEPS iv_terminal_session)

  iv_add_test(iv_terminal_app_tests
    SOURCES
      terminal/app/QuickSettingsTest.cpp
      terminal/app/TerminalEffectsTest.cpp
      terminal/app/TerminalUpdateTest.cpp
    DEPS iv_terminal_app)
  # The fake backend of the store's tests.
  target_include_directories(iv_terminal_app_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/kvstorage")

  iv_add_test(iv_settings_page_tests
    SOURCES settings-page/SettingsPageUpdateTest.cpp
            settings-page/SettingsPageViewTest.cpp
    DEPS iv_settings_page_app iv_settings_page_ui iv_platform iv_ui_kit
         iv_imgui)
  target_compile_definitions(iv_settings_page_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_plugin_core_tests
    SOURCES
      plugin/core/CardFlowTest.cpp
      plugin/core/LayoutTest.cpp
      plugin/core/ManifestTest.cpp
      plugin/core/OverlaySceneTest.cpp
      plugin/core/PluginLogTest.cpp
      plugin/core/ProgramSearchTest.cpp
      plugin/core/RotaryGeometryTest.cpp
      plugin/core/SliderGeometryTest.cpp
      plugin/core/TablesTest.cpp
    DEPS iv_plugin_core)
  target_include_directories(iv_plugin_core_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugin")

  iv_add_test(iv_plugin_lua_tests
    SOURCES plugin/lua/LuaPluginTest.cpp plugin/lua/LuaTaskTest.cpp
      plugin/lua/LuaOverlayTest.cpp plugin/lua/LuaStreamTest.cpp
      plugin/lua/LuaAssetTest.cpp plugin/lua/LuaOptionsTest.cpp
      plugin/lua/LuaPagesTest.cpp plugin/lua/LuaHelperTest.cpp
      plugin/lua/LuaFuzzyTest.cpp
      plugin/lua/LuaLogPainterTest.cpp plugin/lua/LuaConfigTest.cpp
      plugin/lua/LuaLogSourcesTest.cpp plugin/lua/LuaSystemTest.cpp
      plugin/lua/LuaTempFilesTest.cpp plugin/lua/RemoteLogsExampleTest.cpp
    DEPS iv_plugin_lua iv_plugin_core)
  target_include_directories(iv_plugin_lua_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
  target_compile_definitions(iv_plugin_lua_tests
    PRIVATE IV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

  iv_add_test(iv_plugin_host_tests
    SOURCES plugin/host/AaosPluginTest.cpp plugin/host/AdbSourceTest.cpp
      plugin/host/MirrorSourceTest.cpp
      plugin/host/FolderAssetSourceTest.cpp
      plugin/host/PanelSettingsTest.cpp plugin/host/PluginHostTest.cpp
      plugin/host/LogcatPanelSettingsTest.cpp
      plugin/host/LuaLogcatBindingsTest.cpp
      plugin/host/PackUnpackerTest.cpp plugin/host/PidFinderTest.cpp
      plugin/host/PluginOptionSettingsTest.cpp
    DEPS iv_plugin_host iv_plugin_lua iv_plugin_core iv_kvstorage iv_miniz)
  # The fake backend of the store's tests, beside the plugins' support.
  target_include_directories(iv_plugin_host_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugin" "${CMAKE_CURRENT_SOURCE_DIR}/kvstorage")
  target_compile_definitions(iv_plugin_host_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_plugin_ui_tests
    SOURCES plugin/ui/ComponentPainterTest.cpp plugin/ui/ExtensionPanelTest.cpp
            plugin/ui/OverlayPaintTest.cpp
    DEPS iv_plugin_ui iv_plugin_host iv_plugin_lua iv_plugin_core iv_platform
         iv_ui_kit iv_imgui)
  target_include_directories(iv_plugin_ui_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
  target_compile_definitions(iv_plugin_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_scrcpy_ui_tests
    SOURCES
      scrcpy/ui/KeyMapTest.cpp
      scrcpy/ui/ScrcpyWidgetViewTest.cpp
    DEPS iv_scrcpy_ui iv_scrcpy_app iv_platform iv_ui_kit iv_imgui)
  target_compile_definitions(iv_scrcpy_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_menu_bar_app_tests
    SOURCES
      menu-bar/app/MenuBarSourceTest.cpp
      menu-bar/app/MenuBarUpdateTest.cpp
    DEPS iv_menu_bar_app)

  iv_add_test(iv_menu_bar_ui_tests
    SOURCES menu-bar/ui/MenuBarViewTest.cpp
    DEPS iv_menu_bar_ui iv_menu_bar_app iv_platform iv_ui_kit iv_imgui)
  target_compile_definitions(iv_menu_bar_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_integrated_app_tests
    SOURCES integrated/app/IntegratedUpdateTest.cpp
    DEPS iv_integrated_app)

  # The links from the menu bar to the features, their start by themselves,
  # the plugins' window over each mirror, and the parts of the shell: its
  # effects, its layout between runs, and the display of the second mirror.
  iv_add_test(iv_apps_integrated_tests
    SOURCES
      integrated/common/AutoStartTest.cpp
      integrated/common/FeatureLinksTest.cpp
      integrated/common/MirrorSourceChoiceTest.cpp
      integrated/common/PanelOverlayTest.cpp
      integrated/common/PluginTempFilesTest.cpp
      integrated/common/RailButtonsTest.cpp
      integrated/common/SettingsPartsTest.cpp
      integrated/common/ShellPartsTest.cpp
      integrated/common/WindowAdbDeviceChannelTest.cpp
      integrated/common/WindowConfigAccessTest.cpp
      integrated/common/WindowLogAccessTest.cpp
      integrated/common/WindowLogPainterTest.cpp
      integrated/common/WindowLogSourcesTest.cpp
      integrated/common/WindowLogcatPanelsTest.cpp
      integrated/common/WindowSystemAccessTest.cpp
    DEPS iv_apps_integrated iv_imgui)
  # The fakes of the engine's tests: a store of strings, and a pool; and the
  # fake backend of the store's tests.
  target_compile_definitions(iv_apps_integrated_tests
    PRIVATE IV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(iv_apps_integrated_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine
    ${CMAKE_CURRENT_SOURCE_DIR}/kvstorage
    ${CMAKE_CURRENT_SOURCE_DIR}/config/app
    ${CMAKE_CURRENT_SOURCE_DIR}/plugin)

  iv_add_test(iv_integrated_ui_tests
    SOURCES integrated/ui/IntegratedViewTest.cpp
    DEPS iv_integrated_ui iv_integrated_app iv_platform iv_ui_kit iv_imgui)
  target_compile_definitions(iv_integrated_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_terminal_ui_tests
    SOURCES terminal/ui/TerminalWidgetViewTest.cpp
    DEPS iv_terminal_ui iv_terminal_app iv_platform iv_ui_kit iv_imgui)
  target_compile_definitions(iv_terminal_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

  iv_add_test(iv_logcat_ui_tests
    SOURCES logcat/ui/FormatTest.cpp logcat/ui/RowSourceTest.cpp
    DEPS iv_logcat_ui)

  # The views over the real engine, without a window.
  iv_add_test(iv_desktop_ui_tests
    SOURCES integration/DesktopUiTest.cpp
    DEPS iv_apps_common iv_logcat_ui iv_logcat_capture iv_bridge_local
         iv_menu_bar_ui iv_ui_kit iv_platform iv_imgui)
  target_compile_definitions(iv_desktop_ui_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
  # The fake devices that the capture service's tests use.
  target_include_directories(iv_desktop_ui_tests
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/logcat/capture"
            "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")
endif()

# The window draws in a hidden window, and a picture of its pixels is read.
if(IV_BUILD_UI AND NOT EMSCRIPTEN)
  iv_add_test(iv_ui_window_tests
    SOURCES ui-window/DropCollectorTest.cpp ui-window/YuvTextureTest.cpp
    DEPS iv_ui_window iv_imgui)
  # The header of the drops is private to the window.
  target_include_directories(iv_ui_window_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/modules/ui-window/src)

  # Drops of the system on a hidden window.
  iv_add_test(iv_apps_desktop_tests
    SOURCES apps/DesktopDropTest.cpp
    DEPS iv_apps_desktop iv_imgui)
  target_include_directories(iv_apps_desktop_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/logcat/engine")

  # The command line of the desktop integrated app.
  iv_add_test(iv_integrated_desktop_tests
    SOURCES integrated-desktop/IntegratedOptionsTest.cpp
            ${PROJECT_SOURCE_DIR}/apps/desktop-common/IntegratedOptions.cpp
    DEPS iv_base iv_ui_kit iv_integrated_app iv_logcat_app)
  target_include_directories(iv_integrated_desktop_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/apps/desktop-common)
endif()

iv_add_test(iv_table_model_tests
  SOURCES
    table-model/LineBreakTest.cpp
    table-model/TableScrollTest.cpp
    table-model/TableSelectTest.cpp
    table-model/TextPiecesTest.cpp
    table-model/UserColorTest.cpp
    table-model/UserPaletteTest.cpp
  DEPS iv_table_model)

if(IV_BUILD_UI)
  iv_add_test(iv_ui_kit_tests
    SOURCES
      ui-kit/ComponentsTest.cpp
      ui-kit/FontsTest.cpp
      ui-kit/TableWheelTest.cpp
      ui-kit/TextCutTest.cpp
      ui-kit/TextWrapTest.cpp
      ui-kit/VirtualTableTest.cpp
      ui-kit/ThemeTest.cpp
    DEPS iv_ui_kit iv_platform iv_imgui)
  target_compile_definitions(iv_ui_kit_tests
    PRIVATE IV_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
endif()

# The rest needs programs that a browser build does not have.
if(EMSCRIPTEN)
  return()
endif()

# The tool's feature of the loop that prints the log of a device. It has no
# library: the program's own source is built into the test.
iv_add_test(iv_cli_tests
  SOURCES
    cli/LogPrintUpdateTest.cpp
    ${PROJECT_SOURCE_DIR}/apps/cli/LogPrintUpdate.cpp
  DEPS iv_adb iv_io iv_ports)
target_include_directories(iv_cli_tests PRIVATE ${PROJECT_SOURCE_DIR}/apps/cli)

# End to end: providers, platform, engine and core together. Runs the tool and
# checks its exit code, output and error output. i_arguments are separated by '|'.
# The files are read as text: a cache would be written beside them, in the
# sources. The tests of caches copy the files first.
function(iv_add_cli_test name i_arguments code output error)
  if(NOT i_arguments MATCHES "^(devices|logcat)")
    set(i_arguments "--no-cache|${i_arguments}")
  endif()
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND}
      "-DTOOL=$<TARGET_FILE:iv_cli>" "-DARGS=${i_arguments}" "-DCODE=${code}"
      "-DOUTPUT=${output}" "-DERROR=${error}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")
endfunction()

# Four lines, of which the first is not logcat. Every line is a row.
set(IV_SAMPLE "${CMAKE_CURRENT_SOURCE_DIR}/data/Sample.log")
iv_add_cli_test(cli_loads_a_file "${IV_SAMPLE}"
  0 "files: 1[\r\n]+lines: 4[\r\n]+rows: 4" "^$")
iv_add_cli_test(cli_loads_several_files "${IV_SAMPLE}|${IV_SAMPLE}"
  0 "files: 2[\r\n]+lines: 8[\r\n]+rows: 8" "^$")
iv_add_cli_test(cli_reports_a_missing_file "${IV_SAMPLE}|missing.log|${IV_SAMPLE}"
  1 "files: 3[\r\n]+lines: 8[\r\n]+rows: 8" "missing\.log")
iv_add_cli_test(cli_needs_a_file "" 1 "^$" "usage:")

# The rows of the sample are its lines 1 to 4. Line 1 is not logcat: it has only
# a message, and only conditions on the message can match it.
set(IV_MARKER_ROW "Sample\\.log:1: --------- beginning of main")
set(IV_DEBUG_ROW "Sample\\.log:2: 11-29 09:21:04\\.101  1277  1356 D MNLD    : sample debug message")
set(IV_WARNING_ROW "Sample\\.log:3: 11-29 09:21:04\\.102  1277  1356 W MNLD    : sample warning message")
set(IV_INFO_ROW "Sample\\.log:4: 11-29 09:21:04\\.103  2040  2040 I wpa_supplicant: sample info message")
iv_add_cli_test(cli_prints_rows "--rows|1|2|${IV_SAMPLE}"
  0 "rows: 4[\r\n]+[^\r\n]*${IV_DEBUG_ROW}[\r\n]+[^\r\n]*${IV_WARNING_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_prints_the_last_page "--rows|999|1|${IV_SAMPLE}"
  0 "rows: 4[\r\n]+[^\r\n]*${IV_INFO_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_prints_rows_across_files "--rows|3|2|${IV_SAMPLE}|${IV_SAMPLE}"
  0 "rows: 8[\r\n]+[^\r\n]*${IV_INFO_ROW}[\r\n]+[^\r\n]*${IV_MARKER_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_rejects_too_many_rows "--rows|0|20000|${IV_SAMPLE}"
  1 "rows: 4[\r\n]+$" "1 to 10000")
iv_add_cli_test(cli_rejects_a_bad_row_number "--rows|first|1|${IV_SAMPLE}" 1 "^$" "usage:")
iv_add_cli_test(cli_needs_a_row_count "--rows|1" 1 "^$" "usage:")

# Filters. The sample's rows: the marker, D MNLD debug, W MNLD warning,
# I wpa_supplicant. The marker has no tag, so a negative tag filter leaves it.
iv_add_cli_test(cli_filters_out_a_tag "--negative|--tag|MNLD|--rows|0|9|${IV_SAMPLE}"
  0 "rows: 2[\r\n]+[^\r\n]*${IV_MARKER_ROW}[\r\n]+[^\r\n]*${IV_INFO_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_filters_positive "--positive|--level|W|--positive|--tag-i|WPA|--rows|0|9|${IV_SAMPLE}"
  0 "rows: 2[\r\n]+[^\r\n]*${IV_WARNING_ROW} \\[filters 1\\][\r\n]+[^\r\n]*${IV_INFO_ROW} \\[filters 2\\][\r\n]+$" "^$")
# A color filter hides nothing, and a row lists every filter that matches it.
iv_add_cli_test(cli_marks_matching_rows
  "--color|--level|W|--color|--tag|MNLD|--rows|0|9|${IV_SAMPLE}"
  0 "rows: 4[\r\n]+[^\r\n]*${IV_MARKER_ROW}[\r\n]+[^\r\n]*${IV_DEBUG_ROW} \\[filters 2\\][\r\n]+[^\r\n]*${IV_WARNING_ROW} \\[filters 1,2\\][\r\n]+[^\r\n]*${IV_INFO_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_filters_quick_and_negative
  "--negative|--message|debug|--quick|--pid|^1277$|--tid|356|--rows|0|9|${IV_SAMPLE}"
  0 "rows: 1[\r\n]+[^\r\n]*${IV_WARNING_ROW}[\r\n]+$" "^$")
# A pid pattern is found anywhere in the number: 20 is in 2040 only.
iv_add_cli_test(cli_filters_by_pid_pattern "--positive|--pid|20|--rows|0|9|${IV_SAMPLE}"
  0 "rows: 1[\r\n]+[^\r\n]*${IV_INFO_ROW} \\[filters 1\\][\r\n]+$" "^$")
iv_add_cli_test(cli_has_no_case_for_a_pid "--positive|--pid-i|1|${IV_SAMPLE}" 1 "^$" "usage:")
iv_add_cli_test(cli_heeds_case "--positive|--tag|WPA|${IV_SAMPLE}" 0 "rows: 0" "^$")
iv_add_cli_test(cli_rejects_a_bad_pattern "--positive|--level|E|--negative|--message|(|${IV_SAMPLE}"
  1 "^$" "filter 2: invalid pattern")
iv_add_cli_test(cli_rejects_a_bad_quick_filter "--quick|--tag|(|${IV_SAMPLE}"
  1 "^$" "quick filter: invalid pattern")
iv_add_cli_test(cli_rejects_a_blank_filter "--negative|${IV_SAMPLE}" 1 "^$" "filter 1: has no condition")
iv_add_cli_test(cli_condition_needs_a_filter "--tag|x|${IV_SAMPLE}" 1 "^$" "usage:")
iv_add_cli_test(cli_rejects_an_unknown_level "--positive|--level|X|${IV_SAMPLE}" 1 "^$" "usage:")
iv_add_cli_test(cli_rejects_a_repeated_condition "--positive|--tag|a|--tag|b|${IV_SAMPLE}" 1 "^$" "usage:")

# Search. --rows then pages through the hits.
iv_add_cli_test(cli_counts_hits "--search|warning|${IV_SAMPLE}"
  0 "rows: 4[\r\n]+hits: 1[\r\n]+$" "^$")
iv_add_cli_test(cli_prints_hits "--search|sample|--rows|1|5|${IV_SAMPLE}"
  0 "hits: 3[\r\n]+[^\r\n]*${IV_WARNING_ROW}[\r\n]+[^\r\n]*${IV_INFO_ROW}[\r\n]+$" "^$")
iv_add_cli_test(cli_search_heeds_case "--search|SAMPLE|${IV_SAMPLE}" 0 "hits: 0" "^$")
iv_add_cli_test(cli_search_can_ignore_case "--search-i|SAMPLE|${IV_SAMPLE}" 0 "hits: 3" "^$")
iv_add_cli_test(cli_searches_the_search_line "--search|D MNLD: sample|${IV_SAMPLE}"
  0 "hits: 1" "^$")
iv_add_cli_test(cli_needs_the_colon_after_the_tag "--search|D MNLD sample|${IV_SAMPLE}"
  0 "hits: 0" "^$")
iv_add_cli_test(cli_does_not_search_the_line_as_written "--search|D MNLD    : sample|${IV_SAMPLE}"
  0 "hits: 0" "^$")
# Only the lines shown are searched, across files, and hits say what matches them.
iv_add_cli_test(cli_searches_only_shown_lines
  "--negative|--tag|MNLD|--color|--level|I|--search|sample|--rows|0|9|${IV_SAMPLE}|${IV_SAMPLE}"
  0 "rows: 4[\r\n]+hits: 2[\r\n]+[^\r\n]*${IV_INFO_ROW} \\[filters 2\\][\r\n]+[^\r\n]*${IV_INFO_ROW} \\[filters 2\\][\r\n]+$" "^$")
iv_add_cli_test(cli_rejects_a_bad_search "--search|(|${IV_SAMPLE}"
  1 "rows: 4[\r\n]+$" "search: invalid pattern")
iv_add_cli_test(cli_needs_a_search_pattern "--search|${IV_SAMPLE}" 1 "^$" "usage:")
iv_add_cli_test(cli_rejects_two_searches "--search|a|--search|b|${IV_SAMPLE}" 1 "^$" "usage:")

# A file read twice: its cache is built, then read, and the rows are the same.
add_test(NAME cli_builds_then_reads_a_cache
  COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_cli>" "-DSAMPLE=${IV_SAMPLE}"
    "-DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/cli-cache"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/CliCache.cmake")

# The commands about devices. Their work needs an adb server, so only what is
# wrong with the arguments is tested here.
iv_add_cli_test(cli_devices_takes_no_serial "devices|abc" 1 "^$" "usage:")
iv_add_cli_test(cli_logcat_takes_one_serial "logcat|abc|def" 1 "^$" "usage:")
iv_add_cli_test(cli_adb_needs_a_path "devices|--adb" 1 "^$" "usage:")

# The hits in the generated logs, compared with a plain reading of the files.
# The pattern is on the marker at the end of every row.
add_test(NAME cli_search_agrees_with_a_plain_reading
  COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_cli>"
    "-DFOLDER=${CMAKE_CURRENT_SOURCE_DIR}/data/generated" "-DPATTERN=#[0-9a-f]*[0-7]$"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/CompareSearch.cmake")

# The benchmark, on a few kilobytes made by scripts/log_gen.py. It checks the
# counts and every row it fetches. Its timings mean nothing at this size.
set(IV_GENERATED "${CMAKE_CURRENT_SOURCE_DIR}/data/generated")
add_test(NAME bench_checks_generated_logs
  COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_bench>"
    "-DARGS=--no-cache|--block-size|512|--fetches|200|${IV_GENERATED}" -DCODE=0
    "-DOUTPUT=rows checked: [1-9][0-9]*, wrong: 0[\r\n]+counts: match" "-DERROR=^$"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")

# Each filter set must be accepted and give right rows, and a search right hits.
function(iv_add_bench_test name i_arguments output)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_bench>"
      "-DARGS=--no-cache|${i_arguments}|${IV_GENERATED}" -DCODE=0 "-DOUTPUT=${output}" "-DERROR=^$"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")
endfunction()
iv_add_bench_test(bench_runs_plain_filters "--filters|plain|--block-size|512"
  "rows: 50 .*wrong: 0[\r\n]+counts: match")
iv_add_bench_test(bench_runs_mixed_filters "--filters|mixed|--block-size|512"
  "rows: [1-9][0-9]* .*wrong: 0[\r\n]+counts: match")
iv_add_bench_test(bench_runs_sparse_filters "--filters|sparse|--block-size|512"
  "filters: sparse.*wrong: 0[\r\n]+counts: match")
iv_add_bench_test(bench_times_a_search
  "--search|#[0-9a-f]*[0-7]$|--rows|5|--block-size|512"
  "hits: 21[\r\n]+first hits: [0-9].*wrong: 0[\r\n]+counts: match")
add_test(NAME bench_rejects_an_unknown_filter_set
  COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_bench>"
    "-DARGS=--filters|heavy|${IV_GENERATED}" -DCODE=1 "-DOUTPUT=^$" "-DERROR=usage:"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")

# The same logs with every D level turned into I, so that rows no longer have
# the content they were given. The benchmark must notice.
set(IV_CHANGED "${CMAKE_CURRENT_BINARY_DIR}/changed")
foreach(name 000.log 001.log totals.txt)
  file(READ "${IV_GENERATED}/${name}" content)
  string(REPLACE " D " " I " content "${content}")
  file(WRITE "${IV_CHANGED}/${name}" "${content}")
endforeach()
add_test(NAME bench_notices_changed_rows
  COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:iv_bench>"
    "-DARGS=--fetches|200|${IV_CHANGED}" -DCODE=1
    "-DOUTPUT=rows checked: [1-9][0-9]*, wrong: [1-9]" "-DERROR=^$"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")

add_subdirectory(boundaries)

if(IV_BUILD_UI)
  # The gallery draws a frame in a hidden window and saves it, in each theme. This
  # covers the window, the renderer, the UI kit and its fonts together. It needs a
  # desktop session.
  foreach(theme dark light)
    add_test(NAME ui_gallery_draws_the_${theme}_theme
      COMMAND iv_ui_gallery
        --screenshot "${CMAKE_CURRENT_BINARY_DIR}/gallery-${theme}.png" ${theme})
  endforeach()
  add_test(NAME ui_gallery_draws_the_table
    COMMAND iv_ui_gallery
      --screenshot "${CMAKE_CURRENT_BINARY_DIR}/gallery-table.png" dark table)
  foreach(theme dark light)
    add_test(NAME ui_gallery_draws_the_components_${theme}
      COMMAND iv_ui_gallery
        --screenshot "${CMAKE_CURRENT_BINARY_DIR}/gallery-components-${theme}.png"
        ${theme} components)
  endforeach()
  # The desktop app opens a log on its Logcat page in a hidden window and saves
  # what it drew: the engine, the app, the views and the kit together. Like the
  # gallery's, these need a desktop session. The app needs OpenH264.
  function(iv_add_desktop_test name)
    if(TARGET iv_integrated_desktop)
      add_test(NAME ${name}
        COMMAND iv_integrated_desktop
          --screenshot "${CMAKE_CURRENT_BINARY_DIR}/${name}.png" ${ARGN})
    endif()
  endfunction()
  iv_add_desktop_test(desktop_draws_nothing_open dark --page logcat)
  iv_add_desktop_test(desktop_draws_a_log light select "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_a_search dark --search sample "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_filters dark --color-tag MNLD --hide-tag wpa
    --quick sample "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_a_time_filter dark --from 0 --to 23:59
    "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_wrapped_messages dark --lines 4
    "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_the_filter_dialog dark filter "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_the_file_order dark order "${IV_SAMPLE}")
  iv_add_desktop_test(desktop_draws_bookmarks dark bookmark --quick warning
    "${IV_SAMPLE}")
  # The logcat app: its two pages.
  if(TARGET iv_logcat_desktop)
    add_test(NAME logcat_desktop_draws_a_log
      COMMAND iv_logcat_desktop --screenshot
        "${CMAKE_CURRENT_BINARY_DIR}/logcat_desktop_draws_a_log.png" dark
        --search sample "${IV_SAMPLE}")
    add_test(NAME logcat_desktop_draws_the_settings
      COMMAND iv_logcat_desktop --screenshot
        "${CMAKE_CURRENT_BINARY_DIR}/logcat_desktop_draws_the_settings.png" light
        --page settings)
  endif()

  add_test(NAME ui_gallery_draws_the_dialog
    COMMAND iv_ui_gallery
      --screenshot "${CMAKE_CURRENT_BINARY_DIR}/gallery-dialog.png" dark dialog)
  add_test(NAME ui_gallery_draws_the_menu
    COMMAND iv_ui_gallery
      --screenshot "${CMAKE_CURRENT_BINARY_DIR}/gallery-menu.png" dark menu)
endif()

# The example helper keeps the Python code of the schemas.
if(NOT CMAKE_CROSSCOMPILING)
  foreach(schema platform/schema/tunnel scrcpy/shared/schema/mirror)
    get_filename_component(name ${schema} NAME)
    add_test(NAME ${name}_python_is_of_the_schema
      COMMAND ${CMAKE_COMMAND} -D FLATC=$<TARGET_FILE:flatc>
        -D SCHEMA=${PROJECT_SOURCE_DIR}/modules/${schema}.fbs
        -D KEPT=${PROJECT_SOURCE_DIR}/docs/features/remote-adb/examples/remote-backend/${name}_generated.py
        -D WORK=${CMAKE_CURRENT_BINARY_DIR}/${name}-python
        -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckSchemaPython.cmake)
  endforeach()
endif()
