# ==============================================================================
# blockchain::vm
# ==============================================================================

add_library(blockcore_vm STATIC
    WasmHost.cpp
)
add_library(BlockCore::Vm ALIAS blockcore_vm)

target_include_directories(blockcore_vm PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(blockcore_vm PUBLIC
    blockcore_core
    m3
)

set_target_properties(blockcore_vm PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
