iv_add_module(iv_logcat_engine
  SOURCES
    src/BlockList.cpp
    src/BlockProcessor.cpp
    src/BlockReader.cpp
    src/BlockRereader.cpp
    src/BlockScanner.cpp
    src/cache/BlockCodec.cpp
    src/cache/CacheCheck.cpp
    src/cache/CacheWriter.cpp
    src/cache/FileCache.cpp
    src/cache/FileCaches.cpp
    src/cache/Journal.cpp
    src/cache/JournalTask.cpp
    src/cache/JournalWatcher.cpp
    src/cache/PlanSource.cpp
    src/CaptureReader.cpp
    src/CaptureTail.cpp
    src/EventOutbox.cpp
    src/GrowthFeed.cpp
    src/InputManager.cpp
    src/LayerSet.cpp
    src/LayeredBlock.cpp
    src/LoadPipeline.cpp
    src/PanelSet.cpp
    src/Recheck.cpp
    src/RowMap.cpp
    src/RowReader.cpp
    src/RowView.cpp
    src/Run.cpp
    src/RunTasks.cpp
    src/Scans.cpp
    src/Session.cpp
    src/ThreadedEngine.cpp
  DEPS iv_logcat_api iv_logcat_core iv_ports)
# Its sources include each other from src/, as cache/... does.
target_include_directories(iv_logcat_engine PRIVATE src)
# Private: zstd does not show in the headers.
target_link_libraries(iv_logcat_engine PRIVATE libzstd_static)
