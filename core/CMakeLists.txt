cmake_minimum_required(VERSION 3.20)

project(mps_core
    VERSION 0.3.0
    DESCRIPTION "MPS-Office shared C++20 engine"
    LANGUAGES CXX)

option(MPS_CORE_BUILD_TESTS "Build the mps_core test executables" ON)
option(MPS_WERROR "Treat compiler warnings as errors" OFF)

if(NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

function(mps_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
        if(MPS_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
        if(MPS_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# --- MuPDF: PDF rendering and text extraction ------------------------------
# Discovery order:
#   1. MPS_MUPDF_ROOT  - a prebuilt tree (<root>/include, <root>/lib/*.a), used
#      for cross-compiles such as Android where no host package applies.
#   2. pkg-config      - the distro's mupdf.pc, when one is shipped.
#   3. find_path / find_library - plain host lookup.
if(MPS_MUPDF_ROOT)
    set(MPS_MUPDF_INCLUDE_DIRS "${MPS_MUPDF_ROOT}/include")
    set(MPS_MUPDF_LIBRARIES "")
    # Static archives must be linked in dependency order: MuPDF first, then
    # the bundled thirdparty archive it calls into.
    foreach(mupdf_lib mupdf mupdf-third)
        if(EXISTS "${MPS_MUPDF_ROOT}/lib/lib${mupdf_lib}.a")
            list(APPEND MPS_MUPDF_LIBRARIES "${MPS_MUPDF_ROOT}/lib/lib${mupdf_lib}.a")
        endif()
    endforeach()
    if(NOT MPS_MUPDF_LIBRARIES)
        message(FATAL_ERROR
            "MPS_MUPDF_ROOT=${MPS_MUPDF_ROOT} contains no lib/*.a MuPDF archives.")
    endif()
    message(STATUS "MuPDF: prebuilt at ${MPS_MUPDF_ROOT}")
elseif(ANDROID)
    message(FATAL_ERROR
        "Cross-compiling for Android needs a prebuilt MuPDF. Pass "
        "-DMPS_MUPDF_ROOT=<dir> (see android/scripts/build-mupdf-android.sh).")
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MUPDF_PC QUIET mupdf)
    endif()

    if(MUPDF_PC_FOUND)
        set(MPS_MUPDF_LIBRARIES ${MUPDF_PC_LINK_LIBRARIES})
        set(MPS_MUPDF_INCLUDE_DIRS ${MUPDF_PC_INCLUDE_DIRS})
        message(STATUS "MuPDF ${MUPDF_PC_VERSION} found via pkg-config")
    else()
        find_path(MUPDF_INCLUDE_DIR NAMES mupdf/fitz.h)
        find_library(MUPDF_LIBRARY NAMES mupdf)
        if(NOT MUPDF_INCLUDE_DIR OR NOT MUPDF_LIBRARY)
            message(FATAL_ERROR
                "MuPDF development files not found.\n"
                "  Debian/Ubuntu: sudo apt install libmupdf-dev\n"
                "  Fedora:        sudo dnf install mupdf-devel\n"
                "  macOS:         brew install mupdf\n"
                "  Or pass -DMUPDF_INCLUDE_DIR=<dir> -DMUPDF_LIBRARY=<file>.")
        endif()
        set(MPS_MUPDF_LIBRARIES ${MUPDF_LIBRARY})
        set(MPS_MUPDF_INCLUDE_DIRS ${MUPDF_INCLUDE_DIR})
        message(STATUS "MuPDF: ${MUPDF_LIBRARY} (headers: ${MUPDF_INCLUDE_DIR})")
    endif()
endif()

add_library(mps_mupdf INTERFACE IMPORTED)
set_target_properties(mps_mupdf PROPERTIES
    INTERFACE_LINK_LIBRARIES "${MPS_MUPDF_LIBRARIES}")

# MuPDF headers must not add warnings, but marking /usr/include as a system
# directory would hide libstdc++ headers, so only non-implicit dirs are added.
foreach(mupdf_dir IN LISTS MPS_MUPDF_INCLUDE_DIRS)
    if(NOT mupdf_dir IN_LIST CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
        set_property(TARGET mps_mupdf APPEND PROPERTY
            INTERFACE_INCLUDE_DIRECTORIES "${mupdf_dir}")
        set_property(TARGET mps_mupdf APPEND PROPERTY
            INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${mupdf_dir}")
    endif()
endforeach()

# --- Library ---------------------------------------------------------------
add_library(mps_core STATIC
    src/mps_core.cpp
    src/mps_pdf.cpp)
add_library(mps::core ALIAS mps_core)

target_include_directories(mps_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

target_compile_features(mps_core PUBLIC cxx_std_20)
mps_enable_warnings(mps_core)
target_link_libraries(mps_core PUBLIC mps_mupdf)

# std::filesystem needs an explicit library on older GNU toolchains.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.1)
    target_link_libraries(mps_core PUBLIC stdc++fs)
endif()

# --- Tests -----------------------------------------------------------------
if(MPS_CORE_BUILD_TESTS)
    enable_testing()

    add_executable(mps_core_tests tests/test_core.cpp)
    target_link_libraries(mps_core_tests PRIVATE mps::core)
    mps_enable_warnings(mps_core_tests)
    add_test(NAME mps_core_tests COMMAND mps_core_tests)

    add_executable(mps_pdf_tests tests/test_pdf.cpp)
    target_link_libraries(mps_pdf_tests PRIVATE mps::core)
    mps_enable_warnings(mps_pdf_tests)
    add_test(NAME mps_pdf_tests COMMAND mps_pdf_tests)
endif()

# --- Install ---------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS mps_core
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
