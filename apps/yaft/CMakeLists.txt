project(yaft)

add_library(yaft_app_lib OBJECT YaftWidget.cpp keyboard.cpp screen.cpp
                                layout.cpp keymap.cpp config.cpp
                                terminal_adapter.cpp xkb_keys.cpp)
add_library(Yaft::app_lib ALIAS yaft_app_lib)

target_include_directories(yaft_app_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(yaft_app_lib PUBLIC rMlib ghostty-vt util
                                          tomlplusplus::tomlplusplus)

if(APPLE)
  target_link_libraries(yaft_app_lib PUBLIC linux::mxcfb)
endif()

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
target_link_libraries(${PROJECT_NAME} PRIVATE yaft_app_lib rMlib)

add_executable(yaft_reader reader.cpp)
target_link_libraries(yaft_reader PRIVATE yaft_app_lib rMlib)

install(
  TARGETS ${PROJECT_NAME}
  COMPONENT ${PROJECT_NAME}
  DESTINATION ${OPT_PREFIX}bin)

install(
  TARGETS yaft_reader
  COMPONENT ${PROJECT_NAME}
  DESTINATION ${OPT_PREFIX}bin)

install(
  FILES draft/yaft.draft
  COMPONENT ${PROJECT_NAME}
  DESTINATION ${OPT_PREFIX}etc/draft)
install(
  FILES draft/yaft.png
  COMPONENT ${PROJECT_NAME}
  DESTINATION ${OPT_PREFIX}etc/draft/icons)

add_deploy(${PROJECT_NAME})
