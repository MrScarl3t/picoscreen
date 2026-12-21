cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(m3e LANGUAGES C)
  set(M3E_IS_TOP_LEVEL ON)
else()
  set(M3E_IS_TOP_LEVEL OFF)
endif()

if(NOT TARGET lvgl)
  set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/../../third_party/lvgl/lv_conf.h"
      CACHE PATH "PicoScreen LVGL configuration")
  set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
  set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
  set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
  set(LV_FETCH_DEPENDENCIES OFF CACHE BOOL "" FORCE)
  set(LV_USE_FIND_PACKAGE OFF CACHE BOOL "" FORCE)
  set(LV_USE_PKG_CONFIG OFF CACHE BOOL "" FORCE)
  set(LV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../third_party/lvgl"
                   "${CMAKE_BINARY_DIR}/lvgl" EXCLUDE_FROM_ALL)
endif()

if(M3E_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_library(m3e STATIC
  src/m3e_color.c
  src/m3e_palette.c
  src/m3e_type_scale.c
  src/m3e_tokens.c
  src/m3e_overlay.c
  src/m3e_motion.c
  src/m3e_button.c
  src/m3e_button_hold.c
  src/m3e_button_bars.c
  src/m3e_floating_toolbar.c
  src/m3e_card.c
  src/m3e_nav.c
  src/m3e_icon.c
  src/m3e_icon_badge.c
  src/m3e_progress.c
  src/m3e_wavy_progress.c
  src/m3e_modal.c
  src/m3e_snackbar.c
  src/m3e_modal_temp.c
  src/m3e_modal_temp_hold.c
  src/m3e_inputs.c
  src/m3e_slider.c
  src/m3e_viz_graph.c
  src/m3e_series_legend.c
  src/m3e_viz_graph_range.c
  src/m3e_viz_dial.c
  src/m3e_viz_mesh.c
  src/m3e_viz_spool.c)

target_include_directories(m3e
  PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include"
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src")
target_link_libraries(m3e PUBLIC lvgl m)
target_compile_features(m3e PUBLIC c_std_11)
target_compile_options(m3e PRIVATE -Wall -Wextra -Werror -Wpedantic)

option(M3E_BUILD_DUMPER "Build the headless RGB565 snapshot dumper" ${M3E_IS_TOP_LEVEL})
option(M3E_BUILD_GALLERY "Build the SDL2 gallery when SDL2 is available" ${M3E_IS_TOP_LEVEL})

if(M3E_BUILD_DUMPER)
  add_executable(m3e_dump
    gallery/m3e_dump.c
    gallery/m3e_png.c
    gallery/m3e_gallery_ui.c)
  target_link_libraries(m3e_dump PRIVATE m3e)
  target_compile_options(m3e_dump PRIVATE -Wall -Wextra -Werror -Wpedantic)
endif()

if(M3E_BUILD_GALLERY)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
  endif()
  if(SDL2_FOUND)
    add_executable(m3e_gallery
      gallery/m3e_gallery_sdl.c
      gallery/m3e_gallery_ui.c)
    target_link_libraries(m3e_gallery PRIVATE m3e PkgConfig::SDL2)
    target_link_options(m3e_gallery PRIVATE -Wl,--allow-shlib-undefined)
    target_compile_options(m3e_gallery PRIVATE -Wall -Wextra -Werror -Wpedantic)
  else()
    message(STATUS "SDL2 not found; m3e_gallery target disabled")
  endif()
endif()
