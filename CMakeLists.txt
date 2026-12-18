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
  if(ANDROID)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
  endif()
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
  src/romsprites.c
  src/romrules.c
  src/romintro.c
  src/pcintro.c
  src/romui.c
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
  src/crossplay.c
  src/practice.c
  src/drawlist.c
  src/hud.c
  src/screens.c
  src/view.c
)
target_include_directories(aocore PUBLIC src)
target_link_libraries(aocore PRIVATE ZLIB::ZLIB)

add_library(aofront STATIC src/frontend.c src/peer.c src/touch.c src/save.c src/launcher.c src/art.c src/audio.c src/music.c src/romaudio.c
  third_party/opal/opal.c third_party/monocypher/monocypher.c)
target_include_directories(aofront PRIVATE third_party)
target_link_libraries(aofront PUBLIC aocore asterix_sdl PRIVATE ZLIB::ZLIB)
if(WIN32)
  target_link_libraries(aofront PRIVATE ws2_32 bcrypt)
endif()
if(ANDROID)
  add_library(asterix SHARED src/main.c)
  set_target_properties(asterix PROPERTIES OUTPUT_NAME main)
  target_link_libraries(asterix PRIVATE m)
else()
  add_executable(asterix WIN32 src/main.c)
endif()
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
  add_executable(save_test tests/save.c)
  target_link_libraries(save_test PRIVATE aofront)
  set(ASTERIX_TEST_ROM "" CACHE FILEPATH "Optional European SNES cartridge or ZIP")
  add_executable(peer_test tests/peer.c)
  target_link_libraries(peer_test PRIVATE aofront)
  option(ASTERIX_LOOPBACK_TESTS "Run UDP co-op tests on localhost ports 29296 and 29297" OFF)
  if(ASTERIX_LOOPBACK_TESTS)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(data ASTERIX_TEST_DATA ASTERIX_TEST_ROM)
      if(EXISTS "${${data}}")
        add_test(NAME "peer_${data}" COMMAND peer_test "${${data}}")
        add_test(NAME "relay_${data}" COMMAND "${Python3_EXECUTABLE}" -B
                 "${CMAKE_CURRENT_SOURCE_DIR}/tests/relay.py" "$<TARGET_FILE:peer_test>" "${${data}}")
        add_test(NAME "lobby_${data}" COMMAND "${Python3_EXECUTABLE}" -B
                 "${CMAKE_CURRENT_SOURCE_DIR}/tests/relay.py" "$<TARGET_FILE:peer_test>" "${${data}}" --public)
        set_tests_properties("peer_${data}" "relay_${data}" "lobby_${data}" PROPERTIES RESOURCE_LOCK coop_port TIMEOUT 25 ENVIRONMENT "AO_PC_DATA=")
      endif()
    endforeach()
    if(EXISTS "${ASTERIX_TEST_DATA}" AND EXISTS "${ASTERIX_TEST_ROM}")
      add_test(NAME mixed_public COMMAND "${Python3_EXECUTABLE}" -B
               "${CMAKE_CURRENT_SOURCE_DIR}/tests/relay.py" "$<TARGET_FILE:peer_test>"
               "${ASTERIX_TEST_DATA}" --public "${ASTERIX_TEST_ROM}")
      add_test(NAME mixed_private COMMAND "${Python3_EXECUTABLE}" -B
               "${CMAKE_CURRENT_SOURCE_DIR}/tests/relay.py" "$<TARGET_FILE:peer_test>"
               "${ASTERIX_TEST_ROM}" --relay "${ASTERIX_TEST_DATA}")
      set_tests_properties(mixed_public mixed_private PROPERTIES RESOURCE_LOCK coop_port TIMEOUT 25 ENVIRONMENT "AO_PC_DATA=")
    endif()
  endif()
  if(EXISTS "${ASTERIX_TEST_DATA}" AND EXISTS "${ASTERIX_TEST_ROM}")
    add_executable(crossplay_test tests/crossplay.c)
    target_link_libraries(crossplay_test PRIVATE aofront)
    add_test(NAME crossplay COMMAND crossplay_test "${ASTERIX_TEST_DATA}" "${ASTERIX_TEST_ROM}")
    add_test(NAME crossplay_paired COMMAND crossplay_test "${ASTERIX_TEST_ROM}" "${ASTERIX_TEST_ROM}" "${ASTERIX_TEST_DATA}")
    set_tests_properties(crossplay crossplay_paired PROPERTIES ENVIRONMENT "AO_PC_DATA=")
  endif()
  if(EXISTS "${ASTERIX_TEST_DATA}" OR EXISTS "${ASTERIX_TEST_ROM}")
    add_executable(campaign tests/campaign.c)
    target_link_libraries(campaign PRIVATE aocore)
  endif()
  if(EXISTS "${ASTERIX_TEST_ROM}")
    add_executable(cartridge_test tests/cartridge.c)
    target_link_libraries(cartridge_test PRIVATE aocore)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/rom-only")
    add_test(NAME rom_only COMMAND cartridge_test "${ASTERIX_TEST_ROM}")
    add_test(NAME rom_only_saves COMMAND save_test "${ASTERIX_TEST_ROM}")
    add_executable(rom_audio_test tests/romaudio.c)
    target_link_libraries(rom_audio_test PRIVATE aofront)
    add_test(NAME rom_audio COMMAND rom_audio_test "${ASTERIX_TEST_ROM}")
    add_test(NAME rom_only_campaign COMMAND campaign "${ASTERIX_TEST_ROM}")
    set_tests_properties(rom_only rom_only_saves rom_audio rom_only_campaign PROPERTIES TIMEOUT 90
      WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/rom-only"
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;AO_TEST_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-save-rom;AO_PC_DATA=")
  endif()
  if(EXISTS "${ASTERIX_TEST_DATA}")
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
# the first run. See ui/OFL.txt for the Bangers and DM Sans licenses.
function(embed_ui source output)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${source}" AO_BYTES HEX)
  string(REGEX REPLACE "(..)" "0x\\1," AO_BYTES "${AO_BYTES}")
  string(REGEX REPLACE "(....................................................................................................)" "\\1\n" AO_BYTES "${AO_BYTES}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${output}" CONTENT "@AO_BYTES@\n" @ONLY)
endfunction()
embed_ui(ui/text.bin font.inc)
if(NOT ANDROID)
  embed_ui(ui/asterix.png icon.inc)
endif()
target_include_directories(aofront PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
add_custom_command(TARGET asterix POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/OFL.txt" "$<TARGET_FILE_DIR:asterix>/OFL.txt")

add_custom_command(TARGET asterix POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/opal/LICENSE.txt" "$<TARGET_FILE_DIR:asterix>/Opal-LICENSE.txt")
