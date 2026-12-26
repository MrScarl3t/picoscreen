cmake_minimum_required(VERSION 3.20)
project(m3_150_factory VERSION 1.5.0 LANGUAGES C)
option(M3_FACTORY_STANDALONE "Build gallery and tests" ${PROJECT_IS_TOP_LEVEL})
if(M3_FACTORY_STANDALONE)
  include(CTest)
endif()
option(M3_SANITIZE "Instrument the harness, templates and LVGL with ASan and UBSan" OFF)
option(M3_ROBOTO_ENABLE_LARGE "Build Roboto Regular and Medium 40/44/48 px fonts" ON)
option(M3_ROBOTO_ENABLE_MED_LARGE "Build Roboto Medium 30/34/36 px fonts" ON)
set(M3_LVGL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/lvgl" CACHE PATH "LVGL 9.6 source")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(M3_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie)
  add_link_options(-fsanitize=address,undefined -no-pie)
endif()

if(M3_FACTORY_STANDALONE)
  set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/m3_lv_conf.h" CACHE FILEPATH "" FORCE)
  foreach(opt CONFIG_LV_BUILD_DEMOS CONFIG_LV_BUILD_EXAMPLES CONFIG_LV_USE_THORVG LV_FETCH_DEPENDENCIES LV_USE_FIND_PACKAGE LV_USE_PKG_CONFIG LV_BUILD_TESTS)
    set(${opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  add_subdirectory("${M3_LVGL_DIR}" lvgl EXCLUDE_FROM_ALL)
  target_compile_definitions(lvgl PRIVATE _POSIX_C_SOURCE=200809L)
  find_package(PNG REQUIRED)
  add_compile_options(-Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion)
endif()

add_library(m3_factory STATIC core/m3_dp.c core/m3_color.c core/m3_type.c core/m3_roboto_fonts.c
    core/m3_shape.c core/m3_motion.c core/m3_ripple.c core/m3_theme.c core/m3_elevation.c
    core/m3_field.c)
add_library(m3 ALIAS m3_factory)
target_include_directories(m3_factory PUBLIC core templates)
target_link_libraries(m3_factory PUBLIC lvgl m)
target_compile_options(m3_factory PRIVATE -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion)
target_compile_definitions(m3_factory PRIVATE
  M3_ROBOTO_ENABLE_LARGE=$<BOOL:${M3_ROBOTO_ENABLE_LARGE}>
  M3_ROBOTO_ENABLE_MED_LARGE=$<BOOL:${M3_ROBOTO_ENABLE_MED_LARGE}>)
if(M3_FACTORY_STANDALONE)
  add_executable(m3_gallery gallery/main.c)
  target_link_libraries(m3_gallery PRIVATE m3_factory PNG::PNG)
  target_include_directories(m3_gallery PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
endif()
set(M3_DECLARATIONS "")
set(M3_ENTRIES "")

function(m3_test name)
  if(M3_FACTORY_STANDALONE AND BUILD_TESTING)
    add_executable(test_${name} tests/test_${name}.c)
    target_compile_options(test_${name} PRIVATE -UNDEBUG)
    target_link_libraries(test_${name} PRIVATE m3_factory)
    add_test(NAME test_${name} COMMAND test_${name})
  endif()
endfunction()

function(m3_enable name)
  if(NOT name MATCHES "^[a-z][a-z0-9_]*$")
    message(FATAL_ERROR "Invalid component name")
  endif()
  target_sources(m3_factory PRIVATE "templates/m3_tpl_${name}.c")
  m3_test("${name}")
  set(M3_DECLARATIONS "${M3_DECLARATIONS}#include \"m3_tpl_${name}.h\"\n" PARENT_SCOPE)
  set(M3_ENTRIES "${M3_ENTRIES}{\"${name}\", m3_tpl_${name}_demo},\n" PARENT_SCOPE)
endfunction()

m3_test(core)
m3_test(motion_suspend)
m3_test(theme_preserve)
m3_test(overlay_resize)
include(templates/enabled.cmake)
if(M3_FACTORY_STANDALONE)
  configure_file(gallery/registry.h.in registry.h @ONLY)
  add_executable(m3_png_check gallery/png_check.c)
  target_link_libraries(m3_png_check PRIVATE PNG::PNG)
  if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_visual_diff_baseline
      COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_visual_diff_baseline.py"
        "$<TARGET_FILE:m3_png_check>")
  endif()
endif()

m3_test(adaptive_window_class)

target_sources(m3_factory PRIVATE core/m3_a11y_hooks.c)
m3_test(a11y_hooks)

target_sources(m3_factory PRIVATE core/m3_focus_encoder_nav.c)
m3_test(focus_encoder_nav)

target_sources(m3_factory PRIVATE core/m3_dynamic_color_hct.c)
m3_test(dynamic_color_hct)

m3_test(rtl_layout)

target_sources(m3_factory PRIVATE core/m3_material_symbols_subset.c)
m3_test(material_symbols_subset)

target_sources(m3_factory PRIVATE core/m3_ime_bridge.c)
m3_test(ime_bridge)
