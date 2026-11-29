cmake_minimum_required(VERSION 3.14)

project(ptspar
        VERSION 2.0.0
        DESCRIPTION "Neighborhood-preserving graph sparsification ((p, t)-sparsification)"
        LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(PTSPAR_OPENMP "Use OpenMP (parallel trials, centrality scores and verification)" ON)
option(PTSPAR_NATIVE "Optimise for the build machine (-march=native); off for portable binaries" OFF)
option(PTSPAR_BUILD_TESTS "Build the tests" ON)

# Record the exact source revision in the binary (reported by --version and in --stats).
set(PTSPAR_GIT_REVISION "unknown")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" describe --always --dirty --abbrev=12
                  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                  OUTPUT_VARIABLE PTSPAR_GIT_REVISION
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT PTSPAR_GIT_REVISION)
    set(PTSPAR_GIT_REVISION "unknown")
  endif()
endif()

add_executable(ptspar
  src/main.cpp
  src/cli.cpp
  src/graph.cpp
  src/ordering.cpp
  src/ptspar.cpp)

target_compile_features(ptspar PRIVATE cxx_std_17)
set_target_properties(ptspar PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(ptspar PRIVATE
  PTSPAR_VERSION="${PROJECT_VERSION}"
  PTSPAR_GIT_REVISION="${PTSPAR_GIT_REVISION}")

if(MSVC)
  target_compile_options(ptspar PRIVATE /W4)
else()
  target_compile_options(ptspar PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(PTSPAR_NATIVE AND NOT MSVC)
  target_compile_options(ptspar PRIVATE -march=native)
endif()

set(PTSPAR_USES_OPENMP OFF)
if(PTSPAR_OPENMP)
  find_package(OpenMP)
  if(OpenMP_CXX_FOUND)
    target_link_libraries(ptspar PRIVATE OpenMP::OpenMP_CXX)
    set(PTSPAR_USES_OPENMP ON)
  else()
    message(WARNING "OpenMP not found: building a sequential ptspar (results are identical)")
  endif()
endif()
if(NOT PTSPAR_USES_OPENMP AND NOT MSVC)
  target_compile_options(ptspar PRIVATE -Wno-unknown-pragmas)
endif()

install(TARGETS ptspar RUNTIME DESTINATION bin)

if(PTSPAR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
