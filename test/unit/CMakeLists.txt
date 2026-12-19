project(unit-tests)

add_executable(${PROJECT_NAME} TestUnistdpp.cpp TestRMLib.cpp TestYaft.cpp)

find_program(CAT_EXE cat)

target_compile_definitions(
  ${PROJECT_NAME} PRIVATE ASSETS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/assets"
                          CAT_EXE="${CAT_EXE}")

target_link_libraries(${PROJECT_NAME} PRIVATE Catch2::Catch2WithMain unistdpp
                                              rMlib Yaft::app_lib)

# From:
# https://github.com/catchorg/Catch2/blob/devel/docs/cmake-integration.md#catchcmake-and-catchaddtestscmake
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
include(Catch)

# AddressSanitizer intercepts dlopen(), which breaks how sdl2-compat's
# libSDL2.so finds its own libSDL3.so.0: normally ld.so resolves that
# dlopen() call's un-pathed filename using libSDL2.so's own RUNPATH, but
# under ASan the call appears (to ld.so) to originate from the sanitizer
# runtime statically linked into this executable, so it searches *our*
# RUNPATH instead - which doesn't contain SDL3's store path, so it's never
# found. Work around it by handing ctest libSDL2.so's own RUNPATH directly.
if(SANITIZE AND EMULATE)
  # find_package's imported targets are directory-scoped - libs/rMlib's own
  # SDL2::SDL2 (created by its own find_package(SDL2) call) isn't visible in
  # this sibling directory, so look it up again (cheap - SDL2_DIR is cached).
  find_package(SDL2 QUIET)
endif()
if(SANITIZE AND TARGET SDL2::SDL2)
  get_target_property(SDL2_LOCATION SDL2::SDL2 LOCATION)
  execute_process(
    COMMAND readelf -d ${SDL2_LOCATION}
    OUTPUT_VARIABLE SDL2_ELF_DYNAMIC_SECTION
    ERROR_QUIET)
  string(REGEX MATCH "\\(RUNPATH\\)[^\n]*\\[([^]]*)\\]"
               _ "${SDL2_ELF_DYNAMIC_SECTION}")
  if(CMAKE_MATCH_1)
    string(REPLACE ":" ";" SDL2_RUNPATH "${CMAKE_MATCH_1}")
  endif()
endif()

catch_discover_tests(${PROJECT_NAME} EXTRA_ARGS "--allow-running-no-tests"
                      DL_PATHS ${SDL2_RUNPATH})
