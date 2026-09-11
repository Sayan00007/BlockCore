# ==============================================================================
# blockcore_node — CLI executable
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
        BlockCore::Util
        CLI11::CLI11
)

# Install the binary
install(TARGETS blockcore_node
    RUNTIME DESTINATION bin
)
