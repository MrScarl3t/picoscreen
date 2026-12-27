cmake_minimum_required(VERSION 3.20)

project(picoscreen VERSION 0.0.32 LANGUAGES C CXX ASM)

set(PS_RELEASE_VERSION "" CACHE STRING "Packaged release version (defaults to the project version)")
set(PS_BUILD_VERSION "${PROJECT_VERSION}")
if(NOT PS_RELEASE_VERSION STREQUAL "")
  set(_ps_version_part "(0|[1-9][0-9]?[0-9]?[0-9]?[0-9]?[0-9]?)")
  if(NOT PS_RELEASE_VERSION MATCHES "^${_ps_version_part}\\.${_ps_version_part}\\.${_ps_version_part}$")
    message(FATAL_ERROR "Invalid PicoScreen release version: ${PS_RELEASE_VERSION}")
  endif()
  set(PS_BUILD_VERSION "${PS_RELEASE_VERSION}")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(PS_TIER "" CACHE STRING "Build tier: ultra-eco, eco, balanced, pro, full (empty=eco)")
set_property(CACHE PS_TIER PROPERTY STRINGS ultra-eco eco balanced pro full)

option(PS_TIER_ULTRA_ECO "Select the ultra-eco tier" OFF)
option(PS_TIER_ECO "Select the eco tier" OFF)
option(PS_TIER_BALANCED "Select the balanced tier" OFF)
option(PS_TIER_PRO "Select the pro tier" OFF)
option(PS_TIER_FULL "Select the full tier" OFF)

set(_ps_tier_flag_count 0)
foreach(_ps_flag PS_TIER_ULTRA_ECO PS_TIER_ECO PS_TIER_BALANCED PS_TIER_PRO PS_TIER_FULL)
  if(${_ps_flag})
    math(EXPR _ps_tier_flag_count "${_ps_tier_flag_count} + 1")
  endif()
endforeach()

if(_ps_tier_flag_count GREATER 1)
  message(FATAL_ERROR "Multiple PS_TIER_* flags are set; select exactly one tier")
endif()

if(_ps_tier_flag_count EQUAL 1)
  if(NOT PS_TIER STREQUAL "")
    message(FATAL_ERROR "PS_TIER=${PS_TIER} conflicts with a PS_TIER_* flag")
  endif()
  foreach(_ps_pair "PS_TIER_ULTRA_ECO=ultra-eco" "PS_TIER_ECO=eco"
                  "PS_TIER_BALANCED=balanced" "PS_TIER_PRO=pro" "PS_TIER_FULL=full")
    string(REPLACE "=" ";" _ps_pair_list "${_ps_pair}")
    list(GET _ps_pair_list 0 _ps_flag)
    list(GET _ps_pair_list 1 _ps_name)
    if(${_ps_flag})
      set(PS_TIER "${_ps_name}")
    endif()
  endforeach()
elseif(PS_TIER STREQUAL "")
  set(PS_TIER "eco")
endif()

set(_ps_tier_names ultra-eco eco balanced pro full)
list(FIND _ps_tier_names "${PS_TIER}" _ps_tier_index)
if(_ps_tier_index EQUAL -1)
  message(FATAL_ERROR "Invalid PS_TIER='${PS_TIER}'; use ultra-eco, eco, balanced, pro, or full")
endif()
math(EXPR _ps_tier_id "${_ps_tier_index} + 1")

if(_ps_tier_id LESS_EQUAL 2)
  set(_ps_opt_flag "-Oz")
else()
  set(_ps_opt_flag "-Os")
endif()

set(_ps_tls_allowed 0)
if(_ps_tier_id GREATER_EQUAL 4)
  set(_ps_tls_allowed 1)
endif()

option(PS_ENABLE_TLS "Build optional mbedTLS backend for TLS-capable tiers" ON)
set(PS_HAVE_MBEDTLS 0)
set(PS_MBEDTLS_INCLUDE_DIR "")
set(PS_MBEDTLS_LIBS "")
if(_ps_tls_allowed AND PS_ENABLE_TLS)
  find_path(PS_MBEDTLS_INCLUDE_DIR mbedtls/ssl.h)
  find_library(PS_MBEDTLS_SSL_LIB mbedtls)
  find_library(PS_MBEDTLS_X509_LIB x509)
  find_library(PS_MBEDTLS_CRYPTO_LIB crypto)
  if(PS_MBEDTLS_INCLUDE_DIR AND PS_MBEDTLS_SSL_LIB AND PS_MBEDTLS_X509_LIB AND PS_MBEDTLS_CRYPTO_LIB)
    set(PS_HAVE_MBEDTLS 1)
    set(PS_MBEDTLS_LIBS ${PS_MBEDTLS_SSL_LIB} ${PS_MBEDTLS_X509_LIB} ${PS_MBEDTLS_CRYPTO_LIB})
  endif()
endif()

set(PS_BUILD_TESTS_DEFAULT ON)
if(CMAKE_CROSSCOMPILING)
  set(PS_BUILD_TESTS_DEFAULT OFF)
endif()
option(PS_BUILD_TESTS "Build host tests" ${PS_BUILD_TESTS_DEFAULT})
option(PS_OEM_LOCK_DEV "Compile developer mode out of the build" OFF)
if(PS_OEM_LOCK_DEV)
  add_compile_definitions(PS_OEM_LOCK_DEV=1)
endif()
if(CMAKE_CROSSCOMPILING)
  set(PS_BUILD_TESTS OFF CACHE BOOL "Tests are host-only" FORCE)
endif()

set(PS_BUILD_COMMIT "" CACHE STRING "Override the embedded Git commit for source archives")
if(PS_BUILD_COMMIT STREQUAL "")
  execute_process(COMMAND git rev-parse --verify HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE _ps_git_result OUTPUT_VARIABLE PS_BUILD_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT _ps_git_result STREQUAL "0")
    set(PS_BUILD_COMMIT "")
  endif()
endif()
configure_file(cmake/ps_build_config.h.in "${CMAKE_BINARY_DIR}/generated/ps_build_config.h" @ONLY)

add_compile_definitions(_POSIX_C_SOURCE=200809L)

set(PS_PUBLIC_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_BINARY_DIR}/generated")

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options($<$<COMPILE_LANGUAGE:C>:-std=c11>)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-std=c++20>)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
  add_compile_options(-Wall -Wextra -Werror -Wpedantic)
  add_compile_options(-fno-common -ffunction-sections -fdata-sections)
  if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
    add_compile_options("${_ps_opt_flag}" -flto)
    add_link_options(-flto -Wl,--gc-sections -Wl,-s)
  endif()
endif()

set(PS_TIER_CORE_SOURCES)
set(PS_TIER_NET_SOURCES)
set(PS_TIER_UI_SOURCES src/ui/ps_subjects_text.c)
set(PS_TIER_APP_SOURCES)
if(_ps_tier_id GREATER_EQUAL 3)
  list(APPEND PS_TIER_CORE_SOURCES src/core/ps_spools.c)
  list(APPEND PS_TIER_NET_SOURCES src/net/ps_spools_net.c)
  list(APPEND PS_TIER_NET_SOURCES src/net/ps_spools_parse.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_editor.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_editor_layout.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_editor_materials.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_editor_open.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_host.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_cards.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_item.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_pick.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_filter.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_filter_state.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_color_grid.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_modal_spool_color.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_modal_mmu_path.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_dryer.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_spools_remaining.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_system_updates.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_system_updates_pico.c)
  list(APPEND PS_TIER_UI_SOURCES src/ui/screens/ps_system_updates_rows.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_spools.c)
  list(APPEND PS_TIER_CORE_SOURCES src/core/ps_updates.c)
  list(APPEND PS_TIER_NET_SOURCES src/net/ps_updates_net.c)
  list(APPEND PS_TIER_NET_SOURCES src/net/ps_self_update.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_updates.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_updates_check.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_manifest.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_identity.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_install.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_launch.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_path.c)
  list(APPEND PS_TIER_APP_SOURCES src/app/ps_app_self_update_flow.c)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB PS_I18N_JSON CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/i18n/*.json")
add_custom_command(
  OUTPUT "${CMAKE_BINARY_DIR}/generated/ps_i18n_generated.h"
         "${CMAKE_BINARY_DIR}/generated/ps_i18n_generated.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen-i18n.py"
          --output-dir "${CMAKE_BINARY_DIR}/generated"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen-i18n.py" ${PS_I18N_JSON}
  VERBATIM)
add_library(ps_core STATIC
  "${CMAKE_BINARY_DIR}/generated/ps_i18n_generated.h"
  "${CMAKE_BINARY_DIR}/generated/ps_i18n_generated.c"
  src/core/ps_i18n.c
  src/core/ps_err.c
  src/core/ps_str.c
  src/core/ps_file_atomic.c
  src/core/ps_types.c
  src/core/ps_snapshot.c
  src/core/ps_budget.c
  src/core/ps_ui_palette.c
  src/core/ps_intent.c
  src/core/ps_intent_tune_limit.c
  src/core/ps_intent_info.c
  src/core/ps_intent_validate.c
  src/core/ps_intent_validate_caps.c
  src/core/ps_intent_validate_bounds.c
  src/core/ps_files.c
  src/core/ps_inflate.c
  src/core/ps_inflate_huffman.c
  src/core/ps_png_decode.c
  src/core/ps_png_pixels.c
  src/core/ps_thumb_cache.c
  src/core/ps_diag.c
  src/config/ps_settings.c
  src/config/ps_command_usage.c
  src/config/ps_settings_defaults.c
  src/config/ps_settings_parse.c
  src/config/ps_settings_parse_values.c
  src/config/ps_policy.c
  src/config/ps_policy_parse.c
  src/config/ps_cfg.c
  src/config/ps_cfg_write.c
  src/config/ps_device_cfg.c
  src/config/ps_device_cfg_format.c
  src/config/ps_device_cfg_parse.c
  src/config/ps_printers.c
  src/config/ps_printers_caps.c
  src/config/ps_printers_parse.c
  src/config/ps_printers_values.c
  src/config/ps_printers_io.c
  src/layout/ps_hw_guard.c
  src/layout/ps_breakpoint.c
  src/layout/ps_layout.c
  src/layout/ps_layout_write.c
  src/layout/ps_metrics.c
  ${PS_TIER_CORE_SOURCES})
if(NOT EMSCRIPTEN)
  target_sources(ps_core PRIVATE src/config/ps_device_cfg_detect.c)
endif()
target_include_directories(ps_core PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})

add_library(ps_yyjson STATIC third_party/yyjson/yyjson.c)
target_include_directories(ps_yyjson PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/yyjson")
target_compile_options(ps_yyjson PRIVATE -w)

add_library(ps_net STATIC
  src/net/ps_url.c
  src/net/ps_addr.c
  src/net/ps_http.c
  src/net/ps_http_request.c
  src/net/ps_http_async.c
  src/net/ps_http_async_request.c
  src/net/ps_http_connect.c
  src/net/ps_net_socket.c
  src/net/ps_http_parse.c
  src/net/ps_json.c
  src/net/ps_ws.c
  src/net/ps_ws_lifecycle.c
  src/net/ps_ws_random.c
  src/net/ps_ws_connect.c
  src/net/ps_ws_send.c
  src/net/ps_ws_handshake.c
  src/net/ps_ws_accept.c
  src/net/ps_tls.c
  src/net/ps_tls_io.c
  src/net/ps_session.c
  src/net/ps_session_model.c
  src/net/ps_session_parse.c
  src/net/ps_session_subscribe.c
  src/net/ps_session_merge.c
  src/net/ps_session_merge_motion.c
  src/net/ps_session_merge_print.c
  src/net/ps_session_merge_thermal.c
  src/net/ps_session_calibration.c
  src/net/ps_session_calcfg.c
  src/net/ps_session_calcfg_apply.c
  src/net/ps_session_cmd.c
  src/net/ps_session_request.c
  src/net/ps_session_state.c
  src/net/ps_cmd.c
  src/net/ps_cmd_gcode.c
  src/net/ps_moonraker.c
  src/net/ps_moonraker_parse.c
  src/net/ps_moonraker_capabilities.c
  src/net/ps_moonraker_query.c
  src/net/ps_moonraker_query_telemetry.c
  src/net/ps_files_net.c
  src/net/ps_files_parse.c
  src/net/ps_files_parse_jobs.c
  ${PS_TIER_NET_SOURCES})
target_include_directories(ps_net PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})
target_link_libraries(ps_net PUBLIC ps_core ps_yyjson m)
if(PS_HAVE_MBEDTLS)
  target_include_directories(ps_net PRIVATE ${PS_MBEDTLS_INCLUDE_DIR})
  target_link_libraries(ps_net PRIVATE ${PS_MBEDTLS_LIBS})
endif()

if(EMSCRIPTEN)
  add_library(ps_platform STATIC sim/ps_web_platform.c)
  target_link_libraries(ps_platform PUBLIC ps_core)
else()
  find_package(Threads REQUIRED)
  add_library(ps_platform STATIC
  src/platform/ps_fbdev.c
  src/platform/ps_fbdev_surface.c
  src/platform/ps_fbdev_present.c
  src/platform/ps_evdev.c
  src/platform/ps_evdev_map.c
  src/platform/ps_backlight.c
  src/platform/ps_backlight_discover.c
  src/platform/ps_host_metrics.c
  src/platform/ps_net_wifi.c
  src/platform/ps_net_wifi_connect.c
  src/platform/ps_net_wifi_async.c
  src/platform/ps_net_wifi_cmd.c
  src/platform/ps_net_wifi_parse.c
  src/platform/ps_net_wifi_scan_parse.c
    src/platform/ps_usb_mount.c)
  target_link_libraries(ps_platform PUBLIC ps_core Threads::Threads)
endif()
target_include_directories(ps_platform PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})

add_executable(ps-probe src/probe/ps_probe.c)
target_link_libraries(ps-probe PRIVATE ps_net)

set(_ps_lv_conf cmake/ps_lv_conf.h)
if(EMSCRIPTEN)
  set(_ps_lv_conf cmake/ps_web_lv_conf.h)
endif()
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/${_ps_lv_conf}"
    CACHE FILEPATH "LVGL configuration header" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
set(LV_FETCH_DEPENDENCIES OFF CACHE BOOL "" FORCE)
set(LV_USE_FIND_PACKAGE OFF CACHE BOOL "" FORCE)
set(LV_USE_PKG_CONFIG OFF CACHE BOOL "" FORCE)
set(LV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/lvgl EXCLUDE_FROM_ALL)
# Third-party code is not warning-clean under our -Werror policy.
target_compile_options(lvgl PRIVATE -w)

set(M3_FACTORY_STANDALONE OFF CACHE BOOL "" FORCE)
set(M3_ROBOTO_ENABLE_LARGE OFF CACHE BOOL "" FORCE)
set(M3_ROBOTO_ENABLE_MED_LARGE OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/m3_factory)

add_library(ps_ui STATIC
  src/ui/ps_ui.c
  src/ui/ps_ui_state.c
  src/ui/ps_ui_nav.c
  src/ui/ps_ui_style.c
  src/ui/ps_ui_m3.c
  src/ui/ps_ui_symbol_fonts.c
  src/ui/ps_ui_png.c
  src/ui/widgets/ps_ui_button.c
  src/ui/widgets/ps_ui_card.c
  src/ui/widgets/ps_ui_inputs.c
  src/ui/widgets/ps_ui_modal.c
  src/ui/widgets/ps_ui_nav.c
  src/ui/widgets/ps_ui_viz.c
  src/ui/widgets/ps_viz_spool.c
  src/ui/widgets/ps_viz_mesh.c
  src/ui/widgets/ps_temp_dialog.c
  src/ui/ps_ui_settings.c
  src/ui/ps_ui_compare.c
  src/ui/ps_ui_history.c
  src/ui/ps_ui_model_defaults.c
  src/ui/ps_ui_observers.c
  src/ui/ps_ui_config.c
  src/ui/ps_ui_model_reset.c
  src/ui/ps_ui_events.c
  src/ui/ps_ui_intent.c
  src/ui/ps_shell.c
  src/ui/ps_shell_banners.c
  src/ui/ps_shell_estop.c
  src/ui/ps_subjects.c
  src/ui/ps_subjects_update.c
  src/ui/ps_subjects_detail.c
  src/ui/ps_ui_util.c
  src/ui/ps_ui_tpl.c
  src/ui/ps_ui_util_model.c
  src/ui/ps_ui_timers.c
  src/ui/ps_ui_segments.c
  src/ui/ps_ui_cube.c
  src/ui/ps_ui_thumb.c
  src/ui/ps_ui_print_preview.c
  src/ui/screens/ps_home.c
  src/ui/screens/ps_home_overview.c
  src/ui/screens/ps_home_tiles.c
  src/ui/screens/ps_home_tiles_bind.c
  src/ui/screens/ps_home_graph.c
  src/ui/screens/ps_home_library.c
  src/ui/screens/ps_print.c
  src/ui/screens/ps_print_header.c
  src/ui/screens/ps_print_files.c
  src/ui/screens/ps_print_folders.c
  src/ui/screens/ps_print_folder_state.c
  src/ui/screens/ps_print_titles.c
  src/ui/screens/ps_print_layout.c
  src/ui/screens/ps_print_badge.c
  src/ui/screens/ps_print_usb.c
  src/ui/screens/ps_print_actions.c
  src/ui/screens/ps_print_queue.c
  src/ui/screens/ps_print_active.c
  src/ui/screens/ps_modal_stats.c
  src/ui/screens/ps_modal_exclude.c
  src/ui/screens/ps_console.c
  src/ui/screens/ps_console_terminal.c
  src/ui/screens/ps_console_tune.c
  src/ui/screens/ps_console_macros.c
  src/ui/screens/ps_console_calibrate.c
  src/ui/screens/ps_console_calibrate_common.c
  src/ui/screens/ps_console_calibrate_shaper.c
  src/ui/screens/ps_console_calibrate_probe.c
  src/ui/screens/ps_console_calibrate_heaters.c
  src/ui/screens/ps_console_calibrate_pid.c
  src/ui/screens/ps_console_calibrate_tune_all.c
  src/ui/screens/ps_console_commands.c
  src/ui/screens/ps_console_autocomplete.c
  src/ui/screens/ps_console_mesh.c
  src/ui/screens/ps_text_keyboard.c
  src/ui/screens/ps_calibration.c
  src/ui/screens/ps_system.c
  src/ui/screens/ps_system_nav.c
  src/ui/screens/ps_system_pages.c
  src/ui/screens/ps_system_safety.c
  src/ui/screens/ps_system_pages_info.c
  src/ui/screens/ps_system_recovery.c
  src/ui/screens/ps_system_utility.c
  src/ui/screens/ps_system_display.c
  src/ui/screens/ps_modals.c
  src/ui/screens/ps_modal_temp.c
  src/ui/screens/ps_modal_temp_ui.c
  src/ui/screens/ps_modal_camera.c
  src/ui/screens/ps_modal_dryer.c
  src/ui/screens/ps_modal_print.c
  src/ui/screens/ps_modal_usb.c
  src/ui/screens/ps_modals_actions.c
  src/ui/screens/ps_modals_motion.c
  src/ui/screens/ps_modals_preheat.c
  src/ui/screens/ps_modals_light_fans.c
  src/ui/screens/ps_wizard.c
  src/ui/screens/ps_wizard_steps.c
  src/ui/screens/ps_wizard_orientation.c
  src/ui/screens/ps_wizard_extra.c
  src/ui/screens/ps_guide_tour.c
  src/ui/screens/ps_dev.c
  src/ui/screens/ps_dev_cards.c
  src/ui/screens/ps_dev_advanced.c
  src/ui/screens/ps_modal_color.c
  src/ui/screens/ps_system_network.c
  src/ui/screens/ps_system_network_config.c
  src/ui/screens/ps_system_printers.c
  src/ui/ps_overlays.c
  src/ui/ps_overlay_lock.c
  src/ui/ps_overlay_aod.c
  src/ui/ps_overlay_fault.c
  src/ui/ps_usb_banner.c
  src/ui/screens/ps_modal_reset.c
  ${PS_TIER_UI_SOURCES})
target_include_directories(ps_ui PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})
target_link_libraries(ps_ui PUBLIC m3_factory ps_core ps_platform ps_net)

if(EMSCRIPTEN)
  add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/generated/ps_web_benchy.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/site/render-benchy-thumb.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/site/benchy.json"
            "${CMAKE_BINARY_DIR}/generated/ps_web_benchy.inc"
    DEPENDS site/render-benchy-thumb.py site/benchy.json
    VERBATIM)
  add_executable(picoscreen-web sim/ps_web.c sim/ps_mock.c
    "${CMAKE_BINARY_DIR}/generated/ps_web_benchy.inc")
  set_target_properties(picoscreen-web PROPERTIES SUFFIX ".js")
  target_link_libraries(picoscreen-web PRIVATE ps_ui m)
  target_link_options(picoscreen-web PRIVATE -sMODULARIZE=1 -sEXPORT_ES6=1
    -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1 -sFILESYSTEM=0)
  return()
endif()

target_sources(ps_ui PRIVATE
  src/ui/screens/ps_camera_fetch.c
  src/ui/screens/ps_camera_catalog.c
  src/ui/screens/ps_camera_dns.c
  src/ui/screens/ps_camera_jpeg.c
  src/ui/screens/ps_camera_decode.c)
target_link_libraries(ps_ui PRIVATE Threads::Threads)

# Production runtime: single-threaded poll() loop over fbdev, evdev, and Moonraker.
add_library(ps_app STATIC
  src/app/ps_app.c
  src/app/ps_app_stop.c
  src/app/ps_app_model.c
  src/app/ps_app_config.c
  src/app/ps_app_config_backup.c
  src/app/ps_app_settings.c
  src/app/ps_app_settings_display.c
  src/app/ps_app_settings_profile.c
  src/app/ps_app_actions.c
  src/app/ps_app_runtime.c
  src/app/ps_app_display.c
  src/app/ps_app_touch.c
  src/app/ps_app_files.c
  src/app/ps_app_files_model.c
  src/app/ps_app_files_request.c
  src/app/ps_app_usb.c
  src/app/ps_app_loop.c
  src/app/ps_app_loop_seed.c
  src/app/ps_app_loop_ui.c
  src/app/ps_app_bench.c
  src/app/ps_app_cli.c
  src/app/ps_app_session.c
  src/app/ps_app_sync.c
  src/app/ps_app_device.c
  src/app/ps_app_caps.c
  sim/ps_mock.c
  ${PS_TIER_APP_SOURCES})
target_include_directories(ps_app PUBLIC ${PS_PUBLIC_INCLUDE_DIRS}
                                         "${CMAKE_CURRENT_SOURCE_DIR}/sim")
target_link_libraries(ps_app PUBLIC ps_ui ps_net ps_platform m)

add_executable(picoscreen src/app/main.c)
target_link_libraries(picoscreen PRIVATE ps_app)

add_executable(picoscreen-sim
  sim/picoscreen_sim.c
  sim/ps_sim_display.c
  sim/ps_sim_cli.c)
target_include_directories(picoscreen-sim PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/sim")
target_link_libraries(picoscreen-sim PRIVATE ps_app ps_ui ps_net m)

if(NOT CMAKE_CROSSCOMPILING)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
  endif()
  if(SDL2_FOUND)
    target_compile_definitions(picoscreen-sim PRIVATE PS_SIM_HAVE_SDL=1)
    target_link_libraries(picoscreen-sim PRIVATE PkgConfig::SDL2)
    target_link_options(picoscreen-sim PRIVATE -Wl,--allow-shlib-undefined)
  endif()
endif()

if(PS_BUILD_TESTS)
  enable_testing()
  add_library(ps_self_update_net_obj OBJECT src/net/ps_self_update.c)
  target_include_directories(ps_self_update_net_obj PRIVATE src)
  target_compile_options(ps_self_update_net_obj PRIVATE -UNDEBUG -fno-lto)
  add_library(ps_self_update_manifest_obj OBJECT src/app/ps_app_self_update_manifest.c)
  target_include_directories(ps_self_update_manifest_obj PRIVATE ${PS_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(ps_self_update_manifest_obj PRIVATE ps_yyjson)
  target_compile_options(ps_self_update_manifest_obj PRIVATE -UNDEBUG -fno-lto)
  add_library(ps_self_update_ops_obj OBJECT
    src/app/ps_app_self_update_install.c
    src/app/ps_app_self_update_launch.c
    src/app/ps_app_self_update_path.c)
  target_include_directories(ps_self_update_ops_obj PRIVATE ${PS_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(ps_self_update_ops_obj PRIVATE ps_yyjson)
  target_compile_options(ps_self_update_ops_obj PRIVATE -UNDEBUG -fno-lto)

  add_executable(test_self_update tests/test_self_update.c
    $<TARGET_OBJECTS:ps_self_update_net_obj>)
  target_include_directories(test_self_update PRIVATE src)
  target_compile_options(test_self_update PRIVATE -UNDEBUG)
  add_test(NAME self_update COMMAND test_self_update)
  add_executable(test_update_manifest tests/test_update_manifest.c tests/test_update_worker.c
    src/app/ps_app_self_update.c
    src/app/ps_app_self_update_identity.c
    $<TARGET_OBJECTS:ps_self_update_manifest_obj>
    $<TARGET_OBJECTS:ps_self_update_ops_obj>
    $<TARGET_OBJECTS:ps_self_update_net_obj>)
  target_include_directories(test_update_manifest PRIVATE ${PS_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(test_update_manifest PRIVATE ps_yyjson)
  target_compile_options(test_update_manifest PRIVATE -UNDEBUG)
  target_link_options(test_update_manifest PRIVATE "LINKER:--wrap=execve,--wrap=readlink,--wrap=read")
  add_test(NAME update_manifest COMMAND test_update_manifest
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/update_channel.json")
  add_executable(test_update_flow tests/test_update_flow.c
    src/app/ps_app_self_update_flow.c
    $<TARGET_OBJECTS:ps_self_update_manifest_obj>
    $<TARGET_OBJECTS:ps_self_update_ops_obj>
    $<TARGET_OBJECTS:ps_self_update_net_obj>)
  target_include_directories(test_update_flow PRIVATE src "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(test_update_flow PRIVATE ps_yyjson)
  target_compile_options(test_update_flow PRIVATE -UNDEBUG -fno-lto)
  target_link_options(test_update_flow PRIVATE
    "LINKER:--wrap=ps_app_update_launch,--wrap=waitpid")
  add_test(NAME update_flow COMMAND test_update_flow)
  add_test(NAME install_identity
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_install_identity.sh")
  add_test(NAME get_picoscreen
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_get_picoscreen.sh")
  add_test(NAME self_update_helper
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_self_update_helper.sh")
  set_tests_properties(self_update_helper PROPERTIES LABELS "slow")
  add_test(NAME moonraker_registration
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_moonraker_registration.sh")
  add_test(NAME moonraker_zip
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_moonraker_zip.py")
  add_executable(test_generated_manifest tests/test_generated_manifest.c
    $<TARGET_OBJECTS:ps_self_update_manifest_obj>
    $<TARGET_OBJECTS:ps_self_update_net_obj>)
  target_include_directories(test_generated_manifest PRIVATE src)
  target_link_libraries(test_generated_manifest PRIVATE ps_yyjson)
  add_test(NAME release_manifest
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_manifest.py"
            "$<TARGET_FILE:test_generated_manifest>")
  set_tests_properties(release_manifest PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME stage_release_pages
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_stage_release_pages.py")
  add_test(NAME release_workflows
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_workflows.py")
  add_test(NAME i18n
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_i18n.py")
  add_test(NAME capture_html_refs
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_capture_html_refs.py")
  add_test(NAME publish_release
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_publish_release.sh")
  add_library(ps_test_util_obj OBJECT tests/ps_test_util.c)
  target_include_directories(ps_test_util_obj PRIVATE ${PS_PUBLIC_INCLUDE_DIRS} tests)
  target_compile_definitions(ps_test_util_obj PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  add_library(ps_ws_mock_obj OBJECT
    tests/ps_ws_mock.c
    tests/ps_ws_mock_io.c
    tests/ps_ws_test_support.c)
  target_include_directories(ps_ws_mock_obj PRIVATE ${PS_PUBLIC_INCLUDE_DIRS} tests)
  target_compile_definitions(ps_ws_mock_obj PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(ps_ws_mock_obj PRIVATE ps_net)
  foreach(_ps_test core str file_atomic cfg policy http moonraker layout intent ws ws_cmd ws_backoff files thumb_cache)
    add_executable(test_${_ps_test}
      tests/test_${_ps_test}.c
      $<TARGET_OBJECTS:ps_test_util_obj>)
    target_include_directories(test_${_ps_test} PRIVATE tests)
    target_compile_definitions(test_${_ps_test} PRIVATE
      PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(test_${_ps_test} PRIVATE ps_net Threads::Threads m)
    add_test(NAME ${_ps_test} COMMAND test_${_ps_test})
  endforeach()
  target_sources(test_policy PRIVATE tests/test_policy_files.c)
  target_sources(test_ws PRIVATE tests/test_ws_protocol.c tests/test_ws_reconnect.c
    $<TARGET_OBJECTS:ps_ws_mock_obj>)
  target_sources(test_files PRIVATE tests/test_files_network.c tests/test_files_fetch.c)
  target_sources(test_cfg PRIVATE tests/test_cfg_settings.c tests/test_cfg_display.c tests/test_cfg_printers.c tests/test_cfg_harness.c)
  target_sources(test_intent PRIVATE tests/test_intent_extended.c tests/test_intent_phase2.c tests/test_intent_harness.c)
  target_sources(test_moonraker PRIVATE tests/test_moonraker_telemetry.c tests/test_moonraker_calibration.c tests/test_moonraker_k1.c tests/test_moonraker_harness.c)
  target_sources(test_thumb_cache PRIVATE tests/test_thumb_cache_fixtures.c tests/test_thumb_cache_decode.c tests/test_thumb_cache_lru.c)
  target_sources(test_ws_cmd PRIVATE tests/test_ws_cmd_protocol.c
    $<TARGET_OBJECTS:ps_ws_mock_obj>)

  add_executable(test_ui
    tests/test_ui.c
    tests/ps_ui_test_harness.c
    tests/ps_ui_test_widgets.c
    tests/ps_ui_test_captures.c
    tests/test_ui_render.c
    tests/test_ui_temperature.c
    tests/test_ui_appearance.c
    tests/test_ui_wizard_render.c
    tests/test_ui_scroll.c
    tests/test_ui_mmu.c
    tests/test_ui_file_layout.c
    tests/test_ui_file_density.c
    tests/test_ui_display_policy.c
    tests/test_ui_file_titles.c
    tests/test_ui_file_actions.c
    tests/test_ui_memory.c
    tests/test_ui_motion_history.c
    tests/test_ui_updates.c
    tests/test_ui_calibrate_cfg.c
    tests/test_ui_calibration.c
    tests/test_ui_settings.c
    tests/test_ui_autocomplete.c
    tests/test_ui_console_terminal.c
    tests/test_ui_overlays.c
    tests/test_ui_status.c
    tests/test_ui_modals.c
    tests/test_ui_tune_mesh.c
    tests/test_ui_guide.c
    tests/test_ui_screen_size.c
    tests/test_ui_home.c
    tests/test_ui_camera.c
    tests/test_ui_camera_fetch.c
    tests/test_ui_spools_pick.c
    tests/test_ui_spools_remaining.c
    tests/test_ui_spools_editor_fit.c
    tests/test_ui_home_files.c
    tests/test_ui_navigation.c
    tests/test_ui_chamber.c
    tests/test_ui_macros.c
    tests/test_ui_dryer.c
    tests/test_ui_config.c
    tests/test_ui_usb.c
    tests/test_ui_spools_toolbar.c
    tests/test_ui_spools_sorter.c
    tests/test_ui_spools_activity.c
    tests/test_ui_widgets.c
    sim/ps_mock.c
    $<TARGET_OBJECTS:ps_test_util_obj>)
  target_include_directories(test_ui PRIVATE tests sim)
  target_compile_definitions(test_ui PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_ui PRIVATE ps_ui ps_net Threads::Threads m)
  target_link_options(test_ui PRIVATE "LINKER:--wrap=lv_obj_add_event_cb")
  add_test(NAME ui COMMAND test_ui)

  add_executable(test_ui_soak
    tests/test_ui_soak.c
    sim/ps_mock.c
    $<TARGET_OBJECTS:ps_test_util_obj>)
  target_include_directories(test_ui_soak PRIVATE tests sim)
  target_compile_definitions(test_ui_soak PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_ui_soak PRIVATE ps_ui ps_net Threads::Threads m)
  add_test(NAME ui_soak COMMAND test_ui_soak)

  add_executable(test_platform tests/test_platform.c $<TARGET_OBJECTS:ps_test_util_obj>)
  target_sources(test_platform PRIVATE tests/test_platform_fb_evdev.c tests/test_platform_evdev_events.c
    tests/test_platform_power.c tests/test_platform_async_display.c tests/test_platform_input.c
    tests/test_platform_app_seed.c tests/test_platform_model_usb.c tests/test_platform_usb_files.c
    tests/test_platform_file_fetch.c tests/test_platform_bench.c tests/test_platform_followups.c)
  target_compile_definitions(test_platform PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_platform PRIVATE ps_app Threads::Threads m)
  target_link_options(test_platform PRIVATE
    "LINKER:--wrap=ioctl,--wrap=readlink,--wrap=write,--wrap=fsync,--wrap=poll,--wrap=ps_app_self_update_deadline")
  add_test(NAME platform COMMAND test_platform)

  add_executable(test_app_config tests/test_app_config.c $<TARGET_OBJECTS:ps_test_util_obj> tests/test_app_config_runtime.c)
  target_compile_definitions(test_app_config PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_app_config PRIVATE ps_app Threads::Threads m)
  add_test(NAME app_config COMMAND test_app_config)

  add_executable(test_app_switch tests/test_app_switch.c tests/test_app_switch_loopback.c $<TARGET_OBJECTS:ps_test_util_obj> tests/test_app_switch_harness.c)
  target_compile_definitions(test_app_switch PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_app_switch PRIVATE ps_app Threads::Threads m)
  add_test(NAME app_switch COMMAND test_app_switch)

  add_executable(test_device_cfg tests/test_device_cfg.c $<TARGET_OBJECTS:ps_test_util_obj>)
  target_include_directories(test_device_cfg PRIVATE tests)
  target_compile_definitions(test_device_cfg PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_device_cfg PRIVATE ps_core Threads::Threads m)
  add_test(NAME device_cfg COMMAND test_device_cfg)

  add_executable(test_ui_m3
    tests/test_m3e.c
    tests/test_m3e_expressive.c
    tests/test_m3e_interactions.c
    $<TARGET_OBJECTS:ps_test_util_obj>)
  target_include_directories(test_ui_m3 PRIVATE tests)
  target_compile_definitions(test_ui_m3 PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_ui_m3 PRIVATE ps_ui ps_net Threads::Threads m)
  add_test(NAME ui_m3 COMMAND test_ui_m3)

  add_executable(test_http_async tests/test_http_async.c tests/test_http_async_protocol.c $<TARGET_OBJECTS:ps_test_util_obj> tests/test_http_async_harness.c)
  target_include_directories(test_http_async PRIVATE tests)
  target_compile_definitions(test_http_async PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_http_async PRIVATE ps_net Threads::Threads m)
  add_test(NAME http_async COMMAND test_http_async)

  # Low tiers test these features from their own sources to keep shipping targets stripped.
  set(_ps_spools_net_test_extra src/net/ps_spools_net.c src/net/ps_spools_parse.c
                              src/core/ps_spools.c)
  set(_ps_updates_net_test_extra src/net/ps_updates_net.c src/core/ps_updates.c)
  foreach(_ps_test spools_net updates_net)
    add_executable(test_${_ps_test} tests/test_${_ps_test}.c $<TARGET_OBJECTS:ps_test_util_obj>)
    if(_ps_tier_id LESS 3)
      target_sources(test_${_ps_test} PRIVATE ${_ps_${_ps_test}_test_extra})
    endif()
    target_include_directories(test_${_ps_test} PRIVATE tests)
    target_compile_definitions(test_${_ps_test} PRIVATE
      PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(test_${_ps_test} PRIVATE ps_net ps_core Threads::Threads m)
    add_test(NAME ${_ps_test} COMMAND test_${_ps_test})
  endforeach()

  add_executable(test_net_wifi tests/test_net_wifi.c $<TARGET_OBJECTS:ps_test_util_obj> tests/test_net_wifi_commands.c)
  target_include_directories(test_net_wifi PRIVATE tests src/platform)
  target_compile_definitions(test_net_wifi PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_net_wifi PRIVATE ps_platform Threads::Threads m)
  target_link_options(test_net_wifi PRIVATE "LINKER:--wrap=access")
  add_test(NAME net_wifi COMMAND test_net_wifi)

  add_executable(test_fbdev_format tests/test_fbdev_format.c $<TARGET_OBJECTS:ps_test_util_obj>)
  target_compile_definitions(test_fbdev_format PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_fbdev_format PRIVATE ps_platform Threads::Threads m)
  target_link_options(test_fbdev_format PRIVATE "LINKER:--wrap=open,--wrap=ioctl")
  add_test(NAME fbdev_format COMMAND test_fbdev_format)

  add_executable(test_tiers tests/test_tiers.c $<TARGET_OBJECTS:ps_test_util_obj>)
  target_include_directories(test_tiers PRIVATE tests)
  target_compile_definitions(test_tiers PRIVATE
    PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  target_link_libraries(test_tiers PRIVATE ps_net Threads::Threads m)
  add_test(NAME tiers COMMAND test_tiers)
  add_test(NAME bench_tiers
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bench_tiers.sh")
  add_test(NAME tier_strip
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-tier-strip.sh"
            "${CMAKE_BINARY_DIR}" "${_ps_tier_id}")
  find_program(_ps_zig zig)
  find_program(_ps_readelf readelf)
  find_program(_ps_file file)
  find_program(_ps_sha256sum sha256sum)
  find_program(_ps_tar tar)
  find_program(_ps_gzip gzip)
  find_program(_ps_stat stat)
  if(_ps_zig AND _ps_readelf AND _ps_file AND _ps_sha256sum AND
     _ps_tar AND _ps_gzip AND _ps_stat)
    add_test(NAME release_pkg
      COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_pkg.sh")
    set_tests_properties(release_pkg PROPERTIES TIMEOUT 2400)
  else()
    message(STATUS "release_pkg test disabled: missing zig or host packaging tools")
  endif()
endif()
