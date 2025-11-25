cmake_minimum_required(VERSION 3.10)

project(jam_tps VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler warnings
if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# Header-only library interface
add_library(jam_tps INTERFACE)
target_include_directories(jam_tps INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

# Examples executable
add_executable(jam_tps_examples examples.cpp)
target_link_libraries(jam_tps_examples PRIVATE jam_tps)

# Tests executable
add_executable(jam_tps_tests tests.cpp)
target_link_libraries(jam_tps_tests PRIVATE jam_tps)

# Enable testing
enable_testing()
add_test(NAME jam_tps_unit_tests COMMAND jam_tps_tests)

# Installation
install(FILES jam_tps.h DESTINATION include)

# Print build information
message(STATUS "JAM_TPS Transaction Processing System")
message(STATUS "Version: ${PROJECT_VERSION}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
