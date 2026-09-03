# ==============================================================================
# CompilerFlags.cmake — Compiler standards, warnings, sanitizers, LTO
# ==============================================================================

# ------------------------------------------------------------------------------
# C++ Standard: Enforce C++23 globally (fallback C++20 for older toolchains)
# ------------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)          # No GNU extensions; strict ISO C++

# ------------------------------------------------------------------------------
# Compiler Warning Flags (applied to all BlockCore targets via interface library)
# ------------------------------------------------------------------------------

add_library(blockcore_compiler_flags INTERFACE)
add_library(BlockCore::CompilerFlags ALIAS blockcore_compiler_flags)

target_compile_options(blockcore_compiler_flags INTERFACE
    # === Core Warnings (GCC & Clang) ===
    $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>>:
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        -Wshadow
        -Wconversion
        -Wsign-conversion
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wmisleading-indentation
        -Wduplicated-cond
        -Wduplicated-branches
        -Wlogical-op
        -Wnull-dereference
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough
    >

    # === MSVC Warnings (if ever needed) ===
    $<$<CXX_COMPILER_ID:MSVC>:
        /W4
        /WX
        /permissive-
        /w14640        # thread-unsafe static init
        /w14826        # narrowing conversion
        /w14928        # implicit conversion
    >
)

# Release optimizations
target_compile_options(blockcore_compiler_flags INTERFACE
    $<$<AND:$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>,$<CONFIG:Release>>:
        -O3
        -march=native
        -DNDEBUG
    >
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:
        /O2
        /Ob2
        /DNDEBUG
    >
)

# Debug flags
target_compile_options(blockcore_compiler_flags INTERFACE
    $<$<AND:$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>,$<CONFIG:Debug>>:
        -O0
        -g3
        -fno-omit-frame-pointer
    >
)

# ------------------------------------------------------------------------------
# Sanitizers (mutually exclusive toggles from root CMakeLists.txt)
# ------------------------------------------------------------------------------

add_library(blockcore_sanitizer_flags INTERFACE)
add_library(BlockCore::SanitizerFlags ALIAS blockcore_sanitizer_flags)

if(BLOCKCORE_ENABLE_ASAN)
    message(STATUS "[BlockCore] AddressSanitizer ENABLED")
    target_compile_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=address -fno-omit-frame-pointer
    )
    target_link_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=address
    )
endif()

if(BLOCKCORE_ENABLE_TSAN)
    message(STATUS "[BlockCore] ThreadSanitizer ENABLED")
    target_compile_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=thread
    )
    target_link_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=thread
    )
endif()

if(BLOCKCORE_ENABLE_UBSAN)
    message(STATUS "[BlockCore] UndefinedBehaviorSanitizer ENABLED")
    target_compile_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=undefined -fno-omit-frame-pointer
    )
    target_link_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=undefined
    )
endif()

if(BLOCKCORE_ENABLE_MSAN)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "MemorySanitizer is only supported with Clang")
    endif()
    message(STATUS "[BlockCore] MemorySanitizer ENABLED")
    target_compile_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=memory -fno-omit-frame-pointer -fsanitize-memory-track-origins
    )
    target_link_options(blockcore_sanitizer_flags INTERFACE
        -fsanitize=memory
    )
endif()

# ------------------------------------------------------------------------------
# Link-Time Optimization
# ------------------------------------------------------------------------------

if(BLOCKCORE_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _lto_supported OUTPUT _lto_error)
    if(_lto_supported)
        message(STATUS "[BlockCore] LTO ENABLED")
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
    else()
        message(WARNING "[BlockCore] LTO requested but not supported: ${_lto_error}")
    endif()
endif()

# ------------------------------------------------------------------------------
# Code Coverage (GCC/Clang)
# ------------------------------------------------------------------------------

add_library(blockcore_coverage_flags INTERFACE)
add_library(BlockCore::CoverageFlags ALIAS blockcore_coverage_flags)

if(BLOCKCORE_ENABLE_COVERAGE)
    message(STATUS "[BlockCore] Code coverage ENABLED")
    target_compile_options(blockcore_coverage_flags INTERFACE
        --coverage -fprofile-arcs -ftest-coverage
    )
    target_link_options(blockcore_coverage_flags INTERFACE
        --coverage
    )
endif()
