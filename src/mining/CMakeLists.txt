add_library(blockcore_mining STATIC
    Miner.cpp
)

target_include_directories(blockcore_mining
    PUBLIC 
        ${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(blockcore_mining
    PUBLIC
        blockcore_core
)

add_library(BlockCore::Mining ALIAS blockcore_mining)

if(MSVC)
    target_compile_options(blockcore_mining PRIVATE /W4 /WX)
else()
    target_compile_options(blockcore_mining PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
