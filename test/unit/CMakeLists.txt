find_package(Catch2 3 REQUIRED)

add_executable(unit-tests TestYaft.cpp)

find_program(CAT_EXE cat REQUIRED)
# The reference images of matchesGolden()
target_compile_definitions(
  unit-tests PRIVATE ASSETS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/assets"
                     CAT_EXE="${CAT_EXE}")
target_link_libraries(unit-tests PRIVATE Catch2::Catch2WithMain Yaft::app_lib)

include("${Catch2_DIR}/Catch.cmake")
catch_discover_tests(unit-tests)
