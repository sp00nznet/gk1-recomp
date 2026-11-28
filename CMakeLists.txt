# =============================================================================
# Gabriel Knight - static recompilation host (64-bit, clang-cl)
#
#   py -3 run_lift.py        # -> src/recomp/gen/ (from game/SIERRA.EXE)
#   build.cmd                # -> build/gk1.exe
# =============================================================================
cmake_minimum_required(VERSION 3.20)
project(gk1 C CXX)

set(PCRECOMP ${CMAKE_SOURCE_DIR}/../pcrecomp CACHE PATH "pcrecomp checkout")
if(NOT EXISTS ${PCRECOMP}/runtime/dos32/dos32.c)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/dos32; set -DPCRECOMP=")
endif()
if(NOT EXISTS ${PCRECOMP}/runtime/present/present.h)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/present, the window (pcrecomp#213): git -C ${PCRECOMP} pull")
endif()
include(${PCRECOMP}/cmake/pcrecomp_present.cmake)
file(GLOB GEN ${CMAKE_SOURCE_DIR}/src/recomp/gen/recomp_*.c)
if(NOT GEN)
  message(FATAL_ERROR "src/recomp/gen is empty: run `py -3 run_lift.py` first")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(NOT EXISTS ${PCRECOMP}/runtime/dos32/sb.c)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/dos32/sb.c, the Sound Blaster (pcrecomp#220): git -C ${PCRECOMP} pull")
endif()
# The sound: Sierra's drivers drive a Sound Blaster and its FM chip; sb.c is one, on ymfm's OPL3.
set(YMFM ${PCRECOMP}/third_party/ymfm)
add_library(ymfm STATIC ${YMFM}/ymfm_opl.cpp ${YMFM}/ymfm_adpcm.cpp ${YMFM}/ymfm_pcm.cpp)
target_include_directories(ymfm PUBLIC ${YMFM})
add_executable(gk1 ${GEN} src/recomp/gen/image_data.c
  ${PCRECOMP}/runtime/dos32/dos32.c src/runtime/main.c
  ${PCRECOMP}/runtime/dos32/audio.c ${PCRECOMP}/runtime/dos32/sb.c ${PCRECOMP}/runtime/dos32/opl3.cpp)
pcrecomp_present(gk1)
target_include_directories(gk1 PRIVATE src/runtime src/recomp/gen
  ${PCRECOMP}/runtime/dos32 ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(gk1 PRIVATE _CRT_SECURE_NO_WARNINGS RECOMP_YIELD_EVERY=256u RECOMP_DOS32_VGA)
set_source_files_properties(${GEN} src/recomp/gen/image_data.c PROPERTIES
  COMPILE_OPTIONS "/w;-fno-strict-aliasing;-fwrapv;/O1")
target_link_libraries(gk1 PRIVATE ymfm winmm)
