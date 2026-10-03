# ==============================================================================
# BlockCore — Root CMakeLists.txt
# Production-grade P2P Blockchain Node (C++20/C++23)
# ==============================================================================
cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

project(BlockCore
    VERSION     0.1.0
    DESCRIPTION "High-performance, multi-threaded P2P blockchain node"
    LANGUAGES   CXX
)

# ==============================================================================
# Global Project Configuration
# ==============================================================================

# Enforce out-of-source builds
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are strictly prohibited. "
        "Create a build directory: mkdir build && cd build && cmake .."
    )
endif()

# Export compile_commands.json for tooling (clangd, clang-tidy, etc.)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to Release if no build type specified
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "[BlockCore] Defaulting to Release build")
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        "Debug" "Release" "RelWithDebInfo" "MinSizeRel"
    )
endif()

# ==============================================================================
# Build Options (Configurable at cmake invocation)
# ==============================================================================

option(BLOCKCORE_BUILD_TESTS      "Build unit tests (GoogleTest)"          ON)
option(BLOCKCORE_BUILD_CLI        "Build the CLI node executable"          ON)
option(BLOCKCORE_ENABLE_ASAN      "Enable AddressSanitizer"                OFF)
option(BLOCKCORE_ENABLE_TSAN      "Enable ThreadSanitizer"                 OFF)
option(BLOCKCORE_ENABLE_UBSAN     "Enable UndefinedBehaviorSanitizer"      OFF)
option(BLOCKCORE_ENABLE_MSAN      "Enable MemorySanitizer (Clang only)"    OFF)
option(BLOCKCORE_ENABLE_LTO       "Enable Link-Time Optimization"          OFF)
option(BLOCKCORE_ENABLE_COVERAGE  "Enable code coverage instrumentation"   OFF)

# Sanitizer mutual exclusivity check
set(_sanitizer_count 0)
foreach(_san BLOCKCORE_ENABLE_ASAN BLOCKCORE_ENABLE_TSAN BLOCKCORE_ENABLE_MSAN)
    if(${_san})
        math(EXPR _sanitizer_count "${_sanitizer_count} + 1")
    endif()
endforeach()
if(_sanitizer_count GREATER 1)
    message(FATAL_ERROR
        "ASan, TSan, and MSan are mutually exclusive. Enable only one at a time."
    )
endif()

# ==============================================================================
# Include CMake Modules
# ==============================================================================

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CompilerFlags)    # Compiler warnings, standards, sanitizers
include(Dependencies)     # FetchContent for external dependencies

# ==============================================================================
# Library Targets (Modular Architecture)
# ==============================================================================

# blockchain::util — Logger, ThreadPool, infrastructure utilities
add_subdirectory(src/util)

# blockchain::core — Ledger, Block, Transaction, Consensus, Crypto
add_subdirectory(src/core)

# blockchain::storage — Persistence layer (WAL, MemoryStorage)
add_subdirectory(src/storage)

# blockchain::net — Asynchronous P2P networking, wire protocol
add_subdirectory(src/net)

# blockchain::wallet — Wallet, address generation, key management
add_subdirectory(src/wallet)

# blockchain::rpc — JSON-RPC Server
add_subdirectory(src/rpc)
add_subdirectory(src/mining)

# blockchain::vm — WASM Smart Contract VM
add_subdirectory(src/vm)

# ==============================================================================
# Executable Targets
# ==============================================================================

if(BLOCKCORE_BUILD_CLI)
    add_subdirectory(src/cli)
endif()

# ==============================================================================
# Test Targets
# ==============================================================================

if(BLOCKCORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ==============================================================================
# Build Summary
# ==============================================================================

message(STATUS "")
message(STATUS "╔══════════════════════════════════════════════════════════╗")
message(STATUS "║              BlockCore Build Configuration              ║")
message(STATUS "╠══════════════════════════════════════════════════════════╣")
message(STATUS "║  Version:        ${PROJECT_VERSION}")
message(STATUS "║  Build Type:     ${CMAKE_BUILD_TYPE}")
message(STATUS "║  C++ Compiler:   ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "║  C++ Standard:   C++23")
message(STATUS "║  Build Tests:    ${BLOCKCORE_BUILD_TESTS}")
message(STATUS "║  Build CLI:      ${BLOCKCORE_BUILD_CLI}")
message(STATUS "║  ASan:           ${BLOCKCORE_ENABLE_ASAN}")
message(STATUS "║  TSan:           ${BLOCKCORE_ENABLE_TSAN}")
message(STATUS "║  UBSan:          ${BLOCKCORE_ENABLE_UBSAN}")
message(STATUS "║  MSan:           ${BLOCKCORE_ENABLE_MSAN}")
message(STATUS "║  LTO:            ${BLOCKCORE_ENABLE_LTO}")
message(STATUS "║  Coverage:       ${BLOCKCORE_ENABLE_COVERAGE}")
message(STATUS "╚══════════════════════════════════════════════════════════╝")
message(STATUS "")

add_executable(debug_block debug.cpp)
target_link_libraries(debug_block PRIVATE blockcore_core blockcore_wallet)

add_executable(debug_wallet debug_wallet.cpp)
target_link_libraries(debug_wallet PRIVATE blockcore_wallet)
