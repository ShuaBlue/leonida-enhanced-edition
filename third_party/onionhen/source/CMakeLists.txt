# Trimmed for Leonida Enhanced Edition: OnionHEN 570dc82 builds only the four libraries the radio player links
# (libonion_proc, libonion_platform, libonion_elfldr, libNineS) and the player itself. The version header target
# and the kstuff path were removed (nothing here uses them). See third_party/onionhen/VENDORED.md.
cmake_minimum_required (VERSION 3.20)

project("OnionHEN")

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(OnionTarget)
get_filename_component(ONIONHEN_ROOT "${PROJECT_ROOT}/.." ABSOLUTE)
set(ONIONHEN_THIRD_PARTY_DIR "${ONIONHEN_ROOT}/third_party" CACHE PATH
	"Third-party dependency source directory")
set(ONIONHEN_PS5_STUB_DIR "${PROJECT_ROOT}/platform/ps5/stubs")
# ---------------------------------------------------------------------------
# Artifact layout
#   ${CMAKE_BINARY_DIR}/bin  - ELFs (daemon, util, bootstrapper, OnionHEN, ...)
#   ${CMAKE_BINARY_DIR}/lib  - built static libs (libonion_*, ...)
# PS5 system-library stubs stay under source/platform/ps5/stubs.
#
# Default scripts/build.sh uses -B <repo>/build so products land at repo/build/.
# ---------------------------------------------------------------------------
set(ONIONHEN_OUT_BIN "${CMAKE_BINARY_DIR}/bin" CACHE PATH "ELF output directory")
set(ONIONHEN_OUT_LIB "${CMAKE_BINARY_DIR}/lib" CACHE PATH "Built static-lib output directory")

file(MAKE_DIRECTORY "${ONIONHEN_OUT_BIN}" "${ONIONHEN_OUT_LIB}")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${ONIONHEN_OUT_BIN})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${ONIONHEN_OUT_LIB})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${ONIONHEN_OUT_LIB})

# First-party shared contracts - not SYSTEM, so warnings in them are visible.
include_directories("${PROJECT_ROOT}/include")
include_directories(SYSTEM "${PS5_PAYLOAD_SDK}")
include_directories(SYSTEM "${PS5_PAYLOAD_SDK}/include")

# Built libraries first, then PS5 system stubs.
link_directories("${ONIONHEN_OUT_LIB}" "${ONIONHEN_PS5_STUB_DIR}")

add_subdirectory(libonion_proc)
add_subdirectory(libonion_platform)
add_subdirectory(libonion_elfldr)
add_subdirectory(libNineS)
# Leonida Enhanced Edition: the radio player (src/radio/CMakeLists.txt), built against the libraries above.
if(NOT DEFINED VI_PATCH_RADIO_DIR)
	message(FATAL_ERROR "VI_PATCH_RADIO_DIR (src/radio of Leonida Enhanced Edition) is required")
endif()
add_subdirectory("${VI_PATCH_RADIO_DIR}" vi_radio)
