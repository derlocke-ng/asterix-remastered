cmake_minimum_required(VERSION 3.21)
project(asterix C)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" AO_VERSION LIMIT_COUNT 1)
if(NOT AO_VERSION MATCHES "^[0-9]+[.][0-9]+[.][0-9]+(-[a-zA-Z0-9.-]+)?$")
  message(FATAL_ERROR "Invalid VERSION")
endif()
configure_file(src/version.h.in version.h @ONLY)
find_package(ZLIB REQUIRED)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(ASTERIX_SYSTEM_SDL "Use an installed SDL3 instead of building it" OFF)
option(ASTERIX_PREFER_STATIC_SDL "With a system SDL3, link SDL3::SDL3-static when available" ON)

if(ASTERIX_SYSTEM_SDL)
  find_package(SDL3 CONFIG REQUIRED)
  if(ASTERIX_PREFER_STATIC_SDL AND TARGET SDL3::SDL3-static)
    add_library(asterix_sdl INTERFACE)
    target_link_libraries(asterix_sdl INTERFACE SDL3::SDL3-static)
    message(STATUS "SDL3: linking static system library")
  endif()
else()
  # The Linux package includes SDL statically.
  if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
  endif()
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
    URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
  )
  FetchContent_MakeAvailable(SDL3)
endif()

if(NOT TARGET asterix_sdl)
  add_library(asterix_sdl INTERFACE)
  target_link_libraries(asterix_sdl INTERFACE SDL3::SDL3)
endif()

# Everything except the SDL front-end: pure C, no platform dependencies.
add_library(aocore STATIC
  src/common.c
  src/assets.c
  src/disc.c
  src/cartridge.c
  src/lbm.c
  src/level.c
  src/render.c
  src/scale.c
  src/sprite.c
  src/entity.c
  src/player.c
  src/entsim.c
  src/game.c
  src/olympics.c
  src/rugby.c
  src/world.c
  src/practice.c
  src/drawlist.c
  src/hud.c
  src/screens.c
  src/view.c
)
target_include_directories(aocore PUBLIC src)
target_link_libraries(aocore PRIVATE ZLIB::ZLIB)

add_library(aofront STATIC src/frontend.c src/save.c src/launcher.c src/art.c src/audio.c src/music.c)
target_link_libraries(aofront PUBLIC aocore asterix_sdl PRIVATE ZLIB::ZLIB)
add_executable(asterix WIN32 src/main.c)
target_link_libraries(asterix PRIVATE aofront)

foreach(t aocore aofront asterix)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
    target_link_libraries(${t} PRIVATE m)
  endif()
endforeach()

include(CTest)
if(BUILD_TESTING)
  add_executable(scale_test tests/scale.c)
  target_link_libraries(scale_test PRIVATE aocore)
  add_test(NAME scale COMMAND scale_test)
  add_executable(ui_test tests/ui.c)
  target_link_libraries(ui_test PRIVATE aofront)
  add_test(NAME ui COMMAND ui_test)
  set_tests_properties(ui PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;AO_TEST_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-ui")
  set(ASTERIX_TEST_DATA "" CACHE FILEPATH "User-supplied PC game for campaign tests")
  if(EXISTS "${ASTERIX_TEST_DATA}")
    add_executable(campaign tests/campaign.c)
    target_link_libraries(campaign PRIVATE aocore)
    add_executable(save_test tests/save.c)
    target_link_libraries(save_test PRIVATE aofront)
    add_test(NAME saves COMMAND save_test "${ASTERIX_TEST_DATA}")
    set_tests_properties(saves PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;AO_TEST_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-save;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config")
    add_executable(practice_test tests/practice.c)
    target_link_libraries(practice_test PRIVATE aocore)
    add_test(NAME practice COMMAND practice_test "${ASTERIX_TEST_DATA}")
    add_executable(audio_test tests/audio.c)
    target_link_libraries(audio_test PRIVATE aofront)
    add_test(NAME audio COMMAND audio_test "${ASTERIX_TEST_DATA}")
    set_tests_properties(audio PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
    add_executable(launcher_test tests/launcher.c)
    target_link_libraries(launcher_test PRIVATE aofront)
    add_test(NAME launcher COMMAND launcher_test "${ASTERIX_TEST_DATA}")
    set_tests_properties(launcher PROPERTIES ENVIRONMENT
      "AO_TEST_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-ui;SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config")
    add_test(NAME campaign COMMAND campaign "${ASTERIX_TEST_DATA}")
    set(ASTERIX_TEST_ROM "" CACHE FILEPATH "Optional European SNES cartridge or ZIP for native campaign tests")
    if(EXISTS "${ASTERIX_TEST_ROM}")
      add_test(NAME cartridge_saves COMMAND save_test "${ASTERIX_TEST_ROM}")
      file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cartridge")
      set_tests_properties(cartridge_saves PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cartridge"
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;AO_TEST_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-save-snes;AO_PC_DATA=${ASTERIX_TEST_DATA}")
      add_test(NAME cartridge_campaign COMMAND campaign "${ASTERIX_TEST_ROM}")
      set_tests_properties(cartridge_campaign PROPERTIES ENVIRONMENT "AO_PC_DATA=${ASTERIX_TEST_DATA}")
    endif()
  endif()
endif()

# A small OFL type atlas keeps the launcher self-contained, including before
# the first run. See ui/OFL.txt for the Montserrat license.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ui/text.bin)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/ui/text.bin" AO_FONT HEX)
string(REGEX REPLACE "(..)" "0x\\1," AO_FONT "${AO_FONT}")
string(REGEX REPLACE "(....................................................................................................)" "\\1\n" AO_FONT "${AO_FONT}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/font.inc" CONTENT "@AO_FONT@\n" @ONLY)
target_include_directories(aofront PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
add_custom_command(TARGET asterix POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/OFL.txt" "$<TARGET_FILE_DIR:asterix>/OFL.txt")
