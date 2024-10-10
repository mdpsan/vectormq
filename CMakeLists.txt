cmake_minimum_required(VERSION 3.16)
project(vectormq VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Header-only interface library
add_library(vectormq INTERFACE)
target_include_directories(vectormq INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Compiler flags for optimizations
target_compile_options(vectormq INTERFACE
    $<$<CXX_COMPILER_ID:GNU>:-march=native -mtune=native>
    $<$<CXX_COMPILER_ID:Clang>:-march=native -mtune=native>
)

# Enable testing
option(VECTORMQ_BUILD_TESTS "Build unit tests" ON)
option(VECTORMQ_BUILD_BENCHMARKS "Build benchmarks" ON)

if(VECTORMQ_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(VECTORMQ_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

# Installation
include(GNUInstallDirs)
install(TARGETS vectormq EXPORT vectormqTargets)
install(DIRECTORY include/vectormq DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT vectormqTargets
    FILE vectormqTargets.cmake
    NAMESPACE vectormq::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vectormq
)
