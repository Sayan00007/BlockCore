# ==============================================================================
# Target: blockcore_wallet
# Description: Wallet management, key pairs, and addresses
# ==============================================================================

add_library(blockcore_wallet STATIC)
add_library(BlockCore::Wallet ALIAS blockcore_wallet)

target_sources(blockcore_wallet
    PRIVATE
        Wallet.cpp
        WalletManager.cpp
        BIP39.cpp
        BIP32.cpp
)

target_include_directories(blockcore_wallet
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_wallet
    PUBLIC
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::CoverageFlags
        BlockCore::Core
        BlockCore::Util
)
