cmake_minimum_required(VERSION 3.19)

# Prevent in source builds
set(CMAKE_DISABLE_SOURCE_CHANGES ON)
set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)

project(
  reTerm
  VERSION 0.1.0
  LANGUAGES CXX C)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(BuildTypes)

set(CMAKE_CXX_STANDARD "17")

add_subdirectory(vendor EXCLUDE_FROM_ALL)

add_subdirectory(libs)
add_subdirectory(apps)

option(BUILD_TESTS "Build Tests" OFF)
if(${BUILD_TESTS})
  include(CTest)
  enable_testing()
  add_subdirectory(test)
endif()
