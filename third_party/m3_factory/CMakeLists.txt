cmake_minimum_required(VERSION 3.20)

set(_m3_factory_core
  core/m3_a11y_hooks.c
  core/m3_color.c
  core/m3_dp.c
  core/m3_dynamic_color_hct.c
  core/m3_elevation.c
  core/m3_field.c
  core/m3_focus_encoder_nav.c
  core/m3_ime_bridge.c
  core/m3_material_symbols_subset.c
  core/m3_motion.c
  core/m3_ripple.c
  core/m3_roboto_fonts.c
  core/m3_shape.c
  core/m3_theme.c
  core/m3_type.c)

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/templates/enabled.cmake" _m3_enabled)
set(_m3_factory_templates)
foreach(_line IN LISTS _m3_enabled)
  if(_line MATCHES "^[ \t]*m3_enable\\(([a-z0-9_]+)\\)")
    list(APPEND _m3_factory_templates "templates/m3_tpl_${CMAKE_MATCH_1}.c")
  endif()
endforeach()

add_library(m3_factory STATIC ${_m3_factory_core} ${_m3_factory_templates})
target_include_directories(m3_factory PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/core"
  "${CMAKE_CURRENT_LIST_DIR}/templates")
target_link_libraries(m3_factory PUBLIC lvgl m)
target_compile_features(m3_factory PUBLIC c_std_11)
target_compile_options(m3_factory PRIVATE -Wall -Wextra -Wpedantic)
