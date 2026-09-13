# ==============================================================================
# blockchain::storage — Persistence layer (WAL, MemoryStorage)
# ==============================================================================

add_library(blockcore_storage STATIC)
add_library(BlockCore::Storage ALIAS blockcore_storage)

target_sources(blockcore_storage
    PRIVATE
        BinaryBlockStorage.cpp
        MemoryStorage.cpp
        LevelDbStorage.cpp
        StorageFactory.cpp
)

target_include_directories(blockcore_storage
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_storage
    PUBLIC
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::CoverageFlags
        BlockCore::Core
        BlockCore::Util
        leveldb
)
