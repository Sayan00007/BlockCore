add_library(blockcore_rpc STATIC
    RpcServer.cpp
)
add_library(BlockCore::Rpc ALIAS blockcore_rpc)

target_include_directories(blockcore_rpc
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_rpc
    PUBLIC
        blockcore_core
        blockcore_wallet
        blockcore_net
        nlohmann_json::nlohmann_json
        httplib::httplib
    PRIVATE
        blockcore_util
)
