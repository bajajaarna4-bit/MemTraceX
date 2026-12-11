cmake_minimum_required(VERSION 3.20)
project(MemTraceX VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(memtracex INTERFACE)
target_include_directories(memtracex INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
if(MSVC)
    target_compile_options(memtracex INTERFACE /W4 /WX)
else()
    target_compile_options(memtracex INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()

add_executable(memtracex_tests tests/test_memtracex.cpp)
target_link_libraries(memtracex_tests PRIVATE memtracex)
if(MINGW)
    target_link_options(memtracex_tests PRIVATE -static-libgcc -static-libstdc++)
endif()
add_test(NAME memtracex_tests COMMAND memtracex_tests)

add_executable(memtracex_demo examples/demo_growth.cpp)
target_link_libraries(memtracex_demo PRIVATE memtracex)
if(MINGW)
    target_link_options(memtracex_demo PRIVATE -static-libgcc -static-libstdc++)
endif()
