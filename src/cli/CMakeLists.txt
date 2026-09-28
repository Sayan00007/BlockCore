# ==============================================================================
# blockcore_node - CLI executable
# ==============================================================================

add_executable(blockcore_node)

target_sources(blockcore_node
    PRIVATE
        main.cpp
)

target_link_libraries(blockcore_node
    PRIVATE
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::Core
        BlockCore::Net
        BlockCore::Storage
        BlockCore::Wallet
        BlockCore::Rpc
        BlockCore::Mining
        BlockCore::Util
        CLI11::CLI11
)

# Copy web GUI folder to the output directory
add_custom_command(TARGET blockcore_node POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/web $<TARGET_FILE_DIR:blockcore_node>/web
)

# Install the binary
install(TARGETS blockcore_node
    RUNTIME DESTINATION bin
)

# ==============================================================================
# blockcore_cli - RPC Client executable
# ==============================================================================

add_executable(blockcore_cli)

target_sources(blockcore_cli
    PRIVATE
        cli_main.cpp
)

target_link_libraries(blockcore_cli
    PRIVATE
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::Core
        BlockCore::Wallet
        BlockCore::Util
        CLI11::CLI11
        nlohmann_json::nlohmann_json
        httplib::httplib
)

install(TARGETS blockcore_cli
    RUNTIME DESTINATION bin
)

# ==============================================================================
# mine_genesis - Genesis block mining utility
# ==============================================================================

add_executable(mine_genesis)

target_sources(mine_genesis
    PRIVATE
        mine_genesis.cpp
)

target_link_libraries(mine_genesis
    PRIVATE
        BlockCore::Core
        BlockCore::Util
        OpenSSL::Crypto
)
