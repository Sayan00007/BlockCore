# ==============================================================================
# blockchain::core — Ledger, Consensus, Crypto library
# ==============================================================================

add_library(blockcore_core STATIC)
add_library(BlockCore::Core ALIAS blockcore_core)

target_sources(blockcore_core
    PRIVATE
        Block.cpp
        Transaction.cpp
        Chain.cpp
        Crypto.cpp
        Script.cpp
        MerkleTree.cpp
        Mempool.cpp
        Miner.cpp
        Base58.cpp
        Address.cpp
        NetworkParams.cpp
        BlockTree.cpp
)

target_include_directories(blockcore_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_core
    PUBLIC
        BlockCore::CompilerFlags
        BlockCore::SanitizerFlags
        BlockCore::CoverageFlags
        BlockCore::Util
        OpenSSL::Crypto
        nlohmann_json::nlohmann_json
        BlockCore::Vm
        oqs
)
