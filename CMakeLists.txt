cmake_minimum_required(VERSION 3.20)

project(picoscreen VERSION 0.1.0 LANGUAGES C)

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
  set(_ps_target_rss_kib 3584)
  if(_ps_tier_id EQUAL 2)
    set(_ps_target_rss_kib 5120)
  endif()
  set(_ps_motion "off")
  if(_ps_tier_id EQUAL 2)
    set(_ps_motion "essential")
  endif()
else()
  set(_ps_opt_flag "-Os")
  set(_ps_target_rss_kib 0)
  set(_ps_motion "expressive")
endif()

set(_ps_tls_allowed 0)
if(_ps_tier_id GREATER_EQUAL 4)
  set(_ps_tls_allowed 1)
endif()

set(PS_BUILD_TESTS_DEFAULT ON)
if(CMAKE_CROSSCOMPILING)
  set(PS_BUILD_TESTS_DEFAULT OFF)
endif()
option(PS_BUILD_TESTS "Build host tests" ${PS_BUILD_TESTS_DEFAULT})
if(CMAKE_CROSSCOMPILING)
  set(PS_BUILD_TESTS OFF CACHE BOOL "Tests are host-only" FORCE)
endif()

configure_file(cmake/ps_build_config.h.in "${CMAKE_BINARY_DIR}/generated/ps_build_config.h" @ONLY)

add_compile_definitions(_POSIX_C_SOURCE=200809L)

set(PS_PUBLIC_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_BINARY_DIR}/generated")

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-std=c11 -Wall -Wextra -Werror -Wpedantic)
  add_compile_options(-fno-common -ffunction-sections -fdata-sections)
  if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
    add_compile_options("${_ps_opt_flag}" -flto)
    add_link_options(-flto -Wl,--gc-sections -Wl,-s)
  endif()
endif()

add_library(ps_core STATIC
  src/core/ps_err.c
  src/core/ps_types.c
  src/core/ps_snapshot.c
  src/core/ps_budget.c
  src/config/ps_settings.c
  src/config/ps_settings_parse.c
  src/config/ps_cfg.c
  src/config/ps_cfg_write.c)
target_include_directories(ps_core PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})

add_library(ps_yyjson STATIC third_party/yyjson/yyjson.c)
target_include_directories(ps_yyjson PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/yyjson")
target_compile_options(ps_yyjson PRIVATE -w)

add_library(ps_net STATIC
  src/net/ps_url.c
  src/net/ps_http.c
  src/net/ps_http_connect.c
  src/net/ps_http_parse.c
  src/net/ps_json.c
  src/net/ps_moonraker.c
  src/net/ps_moonraker_parse.c
  src/net/ps_moonraker_query.c)
target_include_directories(ps_net PUBLIC ${PS_PUBLIC_INCLUDE_DIRS})
target_link_libraries(ps_net PUBLIC ps_core ps_yyjson m)

add_executable(ps-probe src/probe/ps_probe.c)
target_link_libraries(ps-probe PRIVATE ps_net)

if(PS_BUILD_TESTS)
  enable_testing()
  find_package(Threads REQUIRED)
  foreach(_ps_test core cfg http moonraker)
    add_executable(test_${_ps_test}
      tests/test_${_ps_test}.c
      tests/ps_test_util.c)
    target_include_directories(test_${_ps_test} PRIVATE tests)
    target_compile_definitions(test_${_ps_test} PRIVATE
      PS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(test_${_ps_test} PRIVATE ps_net Threads::Threads m)
    add_test(NAME ${_ps_test} COMMAND test_${_ps_test})
  endforeach()
endif()
