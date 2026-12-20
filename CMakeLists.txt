cmake_minimum_required(VERSION 3.21)

set(CMAKE_DISABLE_SOURCE_CHANGES ON)
set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)

project(
  reTerm
  VERSION 0.1.0
  LANGUAGES CXX C)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(BuildTypes)
set(CMAKE_CXX_STANDARD 17)

option(BUILD_TESTS "Build the unit tests (against rMlib's emulator)" OFF)

# rMlib-Paper-Pro: the device, or its emulator, as it was built
find_package(rMlib-Paper-Pro REQUIRED)
find_package(utf8cpp REQUIRED)
find_package(tomlplusplus REQUIRED)
add_subdirectory(cmake/ghostty-vt)

add_subdirectory(apps/yaft)

if(BUILD_TESTS)
  include(CTest)
  add_subdirectory(test/unit)
endif()
