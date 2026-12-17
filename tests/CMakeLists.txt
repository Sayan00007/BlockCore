# ==============================================================================
# Tests — GoogleTest-based unit test suite
# ==============================================================================

include(GoogleTest)

# ==============================================================================
# Helper: Register a test target with standard boilerplate
# ==============================================================================
function(blockcore_add_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME} ${TEST_SOURCE})

    target_link_libraries(${TEST_NAME}
        PRIVATE
            BlockCore::CompilerFlags
            BlockCore::SanitizerFlags
            BlockCore::CoverageFlags
            GTest::gtest
            GTest::gtest_main
            GTest::gmock
            ${ARGN}     # Additional link targets passed as extra arguments
    )

    gtest_discover_tests(${TEST_NAME}
        PROPERTIES
            TIMEOUT 30
            LABELS "unit"
    )
endfunction()

# ==============================================================================
# Wallet Module Tests
# ==============================================================================

blockcore_add_test(test_wallet
    wallet/test_wallet.cpp
    BlockCore::Wallet
)

blockcore_add_test(test_wallet_manager
    wallet/test_wallet_manager.cpp
    BlockCore::Wallet
    BlockCore::Storage
    BlockCore::Mining
)

# ==============================================================================
# Integration Tests
# ==============================================================================

# ==============================================================================
# Core Module Tests
# ==============================================================================

blockcore_add_test(test_block
    core/test_block.cpp
    BlockCore::Core
)

blockcore_add_test(test_transaction
    core/test_transaction.cpp
    BlockCore::Core
)

blockcore_add_test(test_chain
    core/test_chain.cpp
    BlockCore::Core
)

blockcore_add_test(test_base58
    core/test_base58.cpp
    BlockCore::Core
)

blockcore_add_test(test_crypto
    core/test_crypto.cpp
    BlockCore::Core
)

blockcore_add_test(test_merkle
    core/test_merkle.cpp
    BlockCore::Core
)

blockcore_add_test(test_mempool
    core/test_mempool.cpp
    BlockCore::Core
)

blockcore_add_test(test_miner
    core/test_miner.cpp
    BlockCore::Core
    BlockCore::Storage
)

# ==============================================================================
# Storage Module Tests
# ==============================================================================

blockcore_add_test(test_memory_storage
    storage/test_memory_storage.cpp
    BlockCore::Storage
)

blockcore_add_test(test_binary_storage
    storage/test_binary_storage.cpp
    BlockCore::Storage
)

blockcore_add_test(test_leveldb_storage
    storage/test_leveldb_storage.cpp
    BlockCore::Storage
)

# ==============================================================================
# Networking Module Tests
# ==============================================================================

blockcore_add_test(test_wire_protocol
    net/test_wire_protocol.cpp
    BlockCore::Net
)

blockcore_add_test(test_peer_session
    net/test_peer_session.cpp
    BlockCore::Net
)

blockcore_add_test(test_block_sync_manager
    net/test_block_sync_manager.cpp
    BlockCore::Net
    BlockCore::Storage
)

blockcore_add_test(test_message_dispatcher
    net/test_message_dispatcher.cpp
    BlockCore::Net
)

blockcore_add_test(test_peer_manager
    net/test_peer_manager.cpp
    BlockCore::Net
)

# ==============================================================================
# Utility Module Tests
# ==============================================================================

blockcore_add_test(test_logger
    util/test_logger.cpp
    BlockCore::Util
)

blockcore_add_test(test_thread_pool
    util/test_thread_pool.cpp
    BlockCore::Util
)
