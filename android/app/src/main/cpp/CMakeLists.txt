# Native build for the MPS-Office Android app.
#
# Reuses the shared C++20 core (core/) and links the MuPDF static libraries
# that android/scripts/build-mupdf-android.sh produces per ABI.
cmake_minimum_required(VERSION 3.22)

project(mpspdf LANGUAGES CXX)

set(MPS_CORE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../core"
    CACHE PATH "Path to the MPS-Office core")
set(MPS_THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../third_party"
    CACHE PATH "Path to third_party (holds the prebuilt MuPDF trees)")

if(NOT ANDROID_ABI MATCHES "^(arm64-v8a|armeabi-v7a)$")
    message(FATAL_ERROR "Unsupported Android ABI: ${ANDROID_ABI}")
endif()

# android/scripts/build-mupdf-android.sh stages one tree per ABI name.
set(MPS_MUPDF_ROOT "${MPS_THIRD_PARTY_DIR}/mupdf-android/${ANDROID_ABI}")
if(NOT EXISTS "${MPS_MUPDF_ROOT}/lib/libmupdf.a")
    message(FATAL_ERROR
        "MuPDF for ${ANDROID_ABI} is missing at ${MPS_MUPDF_ROOT}. "
        "Run android/scripts/build-mupdf-android.sh first.")
endif()

# The core is built in-tree, without its host test executables, and with the
# same strict warning policy as the rest of the native code.
set(MPS_CORE_BUILD_TESTS OFF CACHE BOOL "Host tests are not part of the Android build" FORCE)
set(MPS_WERROR ON CACHE BOOL "Treat warnings as errors" FORCE)
add_subdirectory("${MPS_CORE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/mps_core" EXCLUDE_FROM_ALL)

add_library(mpspdf SHARED mps_jni.cpp)

target_compile_options(mpspdf PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Werror)

find_library(JNIGRAPHICS_LIBRARY jnigraphics REQUIRED)
find_library(LOG_LIBRARY log REQUIRED)
find_library(ANDROID_LIBRARY android REQUIRED)

target_link_libraries(mpspdf PRIVATE
    mps::core
    ${JNIGRAPHICS_LIBRARY}
    ${LOG_LIBRARY}
    ${ANDROID_LIBRARY}
    m)
