cmake_minimum_required(VERSION 3.20)

project(mps_core
    VERSION 0.1.0
    DESCRIPTION "MPS-Office shared C++20 engine"
    LANGUAGES CXX)

option(MPS_CORE_BUILD_TESTS "Build the mps_core test executable" ON)

if(NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_library(mps_core STATIC
    src/mps_core.cpp)
add_library(mps::core ALIAS mps_core)

target_include_directories(mps_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

target_compile_features(mps_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(mps_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(mps_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

# std::filesystem needs an explicit library on older GNU toolchains.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.1)
    target_link_libraries(mps_core PUBLIC stdc++fs)
endif()

if(MPS_CORE_BUILD_TESTS)
    enable_testing()

    add_executable(mps_core_tests tests/test_core.cpp)
    target_link_libraries(mps_core_tests PRIVATE mps::core)

    add_test(NAME mps_core_tests COMMAND mps_core_tests)
endif()

include(GNUInstallDirs)
install(TARGETS mps_core
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
