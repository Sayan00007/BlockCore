# ==============================================================================
# blockchain::net — Asynchronous P2P Networking layer
# ==============================================================================

add_library(blockcore_net STATIC)
add_library(BlockCore::Net ALIAS blockcore_net)

target_sources(blockcore_net
    PRIVATE
        PeerServer.cpp
        PeerClient.cpp
        PeerManager.cpp
        WireProtocol.cpp
        MessageDispatcher.cpp
        PeerSession.cpp
        AsioNetworkProtocol.cpp
        BlockSyncManager.cpp
)

target_include_directories(blockcore_net
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_net
    PUBLIC
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::CoverageFlags
        BlockCore::Core
        BlockCore::Util
        BlockCore::Asio
)

if (WIN32)
    target_link_libraries(blockcore_net PUBLIC ws2_32 mswsock)
endif()
