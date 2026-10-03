# ==============================================================================
# Dependencies.cmake — External dependency management via FetchContent
# ==============================================================================

include(FetchContent)

# Policy: Prefer quiet fetching, fail fast on network errors
set(FETCHCONTENT_QUIET OFF)

# ==============================================================================
# 1. OpenSSL (System-installed; required for SHA-256, ECDSA)
# ==============================================================================

if(WIN32)
    set(OPENSSL_ROOT_DIR "C:/Program Files/OpenSSL-Win64")
    add_library(OpenSSL::Crypto UNKNOWN IMPORTED)
    set_target_properties(OpenSSL::Crypto PROPERTIES
        IMPORTED_LOCATION "${OPENSSL_ROOT_DIR}/lib/VC/x64/MD/libcrypto.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${OPENSSL_ROOT_DIR}/include"
    )
    add_library(OpenSSL::SSL UNKNOWN IMPORTED)
    set_target_properties(OpenSSL::SSL PROPERTIES
        IMPORTED_LOCATION "${OPENSSL_ROOT_DIR}/lib/VC/x64/MD/libssl.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${OPENSSL_ROOT_DIR}/include"
    )
    set(OpenSSL_FOUND TRUE)
    message(STATUS "[BlockCore] OpenSSL mapped manually for Windows")
else()
    find_package(OpenSSL 1.1.1 REQUIRED)
    if(OpenSSL_FOUND)
        message(STATUS "[BlockCore] OpenSSL ${OPENSSL_VERSION} found at ${OPENSSL_INCLUDE_DIR}")
    endif()
endif()

# ==============================================================================
# 2. Standalone Asio (Header-only; non-Boost asynchronous networking)
# ==============================================================================

FetchContent_Declare(
    asio
    GIT_REPOSITORY  https://github.com/chriskohlhoff/asio.git
    GIT_TAG         asio-1-30-2
    GIT_SHALLOW     TRUE
    CONFIGURE_COMMAND ""
    BUILD_COMMAND     ""
    INSTALL_COMMAND   ""
)

FetchContent_MakeAvailable(asio)

# Create an INTERFACE target for standalone Asio
add_library(asio_standalone INTERFACE)
add_library(BlockCore::Asio ALIAS asio_standalone)

target_include_directories(asio_standalone SYSTEM INTERFACE
    ${asio_SOURCE_DIR}/asio/include
)

target_compile_definitions(asio_standalone INTERFACE
    ASIO_STANDALONE           # No Boost dependency
    ASIO_NO_DEPRECATED        # Remove deprecated APIs
)

# Asio requires pthreads on Linux
find_package(Threads REQUIRED)
target_link_libraries(asio_standalone INTERFACE Threads::Threads)

# ==============================================================================
# 3. spdlog (High-performance logging; optional backend for our logger)
# ==============================================================================

FetchContent_Declare(
    spdlog
    GIT_REPOSITORY  https://github.com/gabime/spdlog.git
    GIT_TAG         v1.14.1
    GIT_SHALLOW     TRUE
)

set(SPDLOG_BUILD_SHARED OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(spdlog)

# ==============================================================================
# 4. nlohmann/json (Header-only JSON; for RPC and config serialization)
# ==============================================================================

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY  https://github.com/nlohmann/json.git
    GIT_TAG         v3.11.3
    GIT_SHALLOW     TRUE
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json)

# ==============================================================================
# 5. GoogleTest (Unit testing framework; only when tests are enabled)
# ==============================================================================

if(BLOCKCORE_BUILD_TESTS)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY  https://github.com/google/googletest.git
        GIT_TAG         v1.15.2
        GIT_SHALLOW     TRUE
    )

    # Prevent GTest from overriding parent project compiler/linker settings
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(BUILD_GMOCK ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

    FetchContent_MakeAvailable(googletest)

    message(STATUS "[BlockCore] GoogleTest fetched for unit testing")
endif()

# ==============================================================================
# 6. CLI11 (Command-line argument parser for the node executable)
# ==============================================================================

FetchContent_Declare(
    cli11
    GIT_REPOSITORY  https://github.com/CLIUtils/CLI11.git
    GIT_TAG         v2.4.2
    GIT_SHALLOW     TRUE
)

set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(cli11)

# ==============================================================================
# 7. cpp-httplib (Header-only HTTP/HTTPS server and client; for JSON-RPC)
# ==============================================================================

FetchContent_Declare(
    cpp_httplib
    GIT_REPOSITORY  https://github.com/yhirose/cpp-httplib.git
    GIT_TAG         v0.18.1
    GIT_SHALLOW     TRUE
)

FetchContent_MakeAvailable(cpp_httplib)

# ==============================================================================
# 8. LevelDB (On-disk Key-Value Store; for persistent blockchain storage)
# ==============================================================================

FetchContent_Declare(
    leveldb
    GIT_REPOSITORY  https://github.com/google/leveldb.git
    GIT_TAG         1.23
    GIT_SHALLOW     TRUE
)

set(LEVELDB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LEVELDB_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(leveldb)

# ==============================================================================
# 9. Wasm3 (WebAssembly interpreter for smart contracts)
# ==============================================================================

FetchContent_Declare(
    wasm3
    GIT_REPOSITORY  https://github.com/wasm3/wasm3.git
    GIT_TAG         v0.5.0
    GIT_SHALLOW     TRUE
)

set(BUILD_WASI OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(wasm3)

# ==============================================================================
# 10. liboqs (Open Quantum Safe wrapper for Post-Quantum Crypto)
# ==============================================================================

FetchContent_Declare(
    liboqs
    GIT_REPOSITORY  https://github.com/open-quantum-safe/liboqs.git
    GIT_TAG         0.10.1
    GIT_SHALLOW     TRUE
)

set(OQS_BUILD_ONLY_LIB ON CACHE BOOL "" FORCE)
set(OQS_USE_OPENSSL OFF CACHE BOOL "" FORCE)
set(OQS_ENABLE_KEM OFF CACHE BOOL "" FORCE)
set(OQS_ENABLE_SIG_DILITHIUM ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(liboqs)

target_include_directories(oqs INTERFACE $<BUILD_INTERFACE:${liboqs_BINARY_DIR}/include>)
