project(yaft)

add_library(yaft_app_lib OBJECT YaftWidget.cpp keyboard.cpp screen.cpp
                                layout.cpp keymap.cpp config.cpp
                                terminal_adapter.cpp xkb_keys.cpp)
add_library(Yaft::app_lib ALIAS yaft_app_lib)

target_include_directories(yaft_app_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

# util: forkpty
target_link_libraries(
  yaft_app_lib PUBLIC rMlib::rMlib rMlib::unistdpp ghostty-vt util
                      tomlplusplus::tomlplusplus utf8cpp::utf8cpp)

# Standard keyboard layouts for physical keyboards, where xkbcommon is
# available (the Paper Pro build); else only the keymaps of keymap.h.
find_package(PkgConfig)
if(PkgConfig_FOUND)
  pkg_check_modules(XKBCOMMON IMPORTED_TARGET xkbcommon)
endif()
if(XKBCOMMON_FOUND)
  target_compile_definitions(yaft_app_lib PUBLIC YAFT_XKB)
  target_link_libraries(yaft_app_lib PUBLIC PkgConfig::XKBCOMMON)
endif()

add_executable(${PROJECT_NAME} main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE yaft_app_lib)
# The terminal is Yaft's; the app is reTerm
set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME reterm)

add_executable(yaft_reader reader.cpp)
target_link_libraries(yaft_reader PRIVATE yaft_app_lib)

install(TARGETS ${PROJECT_NAME} DESTINATION bin)
