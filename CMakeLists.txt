cmake_minimum_required(VERSION 3.28)
project(Speedometer VERSION 0.7.0 LANGUAGES C CXX RC)
# "-rc.1" and so on for a test build, empty for a release.
set(VERSION_SUFFIX "-rc.1")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static CRT: the shipped .asi must not need the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "" FORCE)
add_compile_options(/W4 /permissive- /utf-8)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

include(cmake/deps.cmake)

add_library(sp_mod STATIC
  src/core/speed.cpp
  src/core/layout.cpp
  src/core/shape_path.cpp
  src/core/gauge.cpp
  src/core/limit_sign.cpp
  src/game/safe_mem.cpp
  src/game/image.cpp
  src/game/hookset.cpp
  src/game/player_vehicle.cpp
  src/game/minimap_driver.cpp
  src/game/road_limit.cpp
  src/game/gauge_render.cpp
  src/game/ring_hud.cpp
  src/game/mod.cpp
  src/phone/app_list.cpp
  src/phone/app_drawing.cpp
  src/phone/dualsense.cpp
  src/phone/font.cpp
  src/phone/phone.cpp
  src/phone/phone_app.cpp
  src/phone/phone_keys.cpp
  src/phone/phone_screen.cpp
  src/plugin/log.cpp
  src/plugin/config.cpp)
target_include_directories(sp_mod PUBLIC src)
target_link_libraries(sp_mod PUBLIC minhook user32 hid cfgmgr32)

# The same mod in five versions. SpeedometerPhone has the settings app on the in-game phone; the
# others are fixed to mph or km/h, with or without the speed limit sign.
foreach(name SpeedometerPhone Speedometer SpeedometerLimit SpeedometerKmh SpeedometerKmhLimit)
  # The details Windows shows in the file's properties.
  configure_file(src/plugin/version.rc.in ${name}.rc @ONLY)
  add_library(${name} SHARED src/plugin/dllmain.cpp ${CMAKE_CURRENT_BINARY_DIR}/${name}.rc)
  target_link_libraries(${name} PRIVATE sp_mod)
  target_compile_definitions(${name} PRIVATE SPEEDOMETER_VERSION="${PROJECT_VERSION}${VERSION_SUFFIX}")
  target_link_options(${name} PRIVATE $<$<CONFIG:Release>:/RELEASE>)  # writes the file's checksum
  set_target_properties(${name} PROPERTIES SUFFIX ".asi" PREFIX "")
endforeach()
target_compile_definitions(SpeedometerPhone PRIVATE SPEEDOMETER_PHONE)
target_compile_definitions(SpeedometerLimit PRIVATE SPEEDOMETER_LIMIT_SIGN)
target_compile_definitions(SpeedometerKmh PRIVATE SPEEDOMETER_KMH)
target_compile_definitions(SpeedometerKmhLimit PRIVATE SPEEDOMETER_KMH SPEEDOMETER_LIMIT_SIGN)

enable_testing()
add_executable(sp_tests tests/image_test.cpp tests/hookset_test.cpp tests/speed_test.cpp
  tests/layout_test.cpp tests/player_vehicle_test.cpp tests/minimap_driver_test.cpp
  tests/addresses_test.cpp tests/config_test.cpp tests/shape_path_test.cpp tests/gauge_test.cpp
  tests/limit_sign_test.cpp tests/road_limit_test.cpp tests/ring_hud_test.cpp
  tests/gauge_render_test.cpp tests/app_list_test.cpp
  tests/dualsense_test.cpp tests/phone_app_test.cpp tests/app_drawing_test.cpp
  tests/phone_screen_test.cpp)
target_link_libraries(sp_tests PRIVATE sp_mod GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(sp_tests DISCOVERY_MODE PRE_TEST)
