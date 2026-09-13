# ==============================================================================
# blockchain::util — Infrastructure library (Logger, ThreadPool)
# ==============================================================================

add_library(blockcore_util STATIC)
add_library(BlockCore::Util ALIAS blockcore_util)

target_sources(blockcore_util
    PRIVATE
        Logger.cpp
        ThreadPool.cpp
        Config.cpp
)

target_include_directories(blockcore_util
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_util
    PUBLIC
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::CoverageFlags
        spdlog::spdlog
        Threads::Threads
)
