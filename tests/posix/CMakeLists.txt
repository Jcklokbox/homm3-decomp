# A folder of packs made by tools/language_pack.py (docs/localization.md).
set(HOMM3_LANGUAGES "$ENV{HOMM3_LANGUAGES}" CACHE PATH
    "Folder of language packs for the language tests; empty skips them")

if(HOMM3_PLATFORM STREQUAL "Web")
  # The browser build: the page in a headless Chromium, driven by the same
  # replays as the gameplay test below, with the installed game served
  # from HOMM3_DATA and the player's folder in IndexedDB. HOMM3_CHROMIUM
  # names the browser and HOMM3_WEB_REFERENCE, if set, a finished
  # gameplay run of the Linux build to compare the screenshots with, with its
  # language run beside it. The test reports itself skipped without data or
  # without a browser.
  set(HOMM3_CHROMIUM "$ENV{HOMM3_CHROMIUM}" CACHE FILEPATH "Chromium for the browser test")
  set(HOMM3_WEB_REFERENCE "$ENV{HOMM3_WEB_REFERENCE}" CACHE PATH
      "The Linux build's tests/gameplay folder to compare the browser's screenshots with")
  find_program(HOMM3_NODE node REQUIRED)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME browser
    COMMAND "${HOMM3_NODE}" "${PROJECT_SOURCE_DIR}/web/test/browser-test.mjs"
      --page "$<TARGET_FILE_DIR:Heroes3>" --data "${HOMM3_DATA}" --chromium "${HOMM3_CHROMIUM}"
      --python "${Python3_EXECUTABLE}"
      --replays "${CMAKE_CURRENT_SOURCE_DIR}/replay" --work "${CMAKE_CURRENT_BINARY_DIR}/browser"
      --languages "${HOMM3_LANGUAGES}" --reference "${HOMM3_WEB_REFERENCE}")
  set_tests_properties(browser PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" RESOURCE_LOCK browser TIMEOUT 3600)
  return()
endif()

# Checks of the platform layer, with no game data.
add_executable(homm3_platform_tests platform.cpp)
target_include_directories(homm3_platform_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/vendor/zlib-1.1.3")
target_link_libraries(homm3_platform_tests PRIVATE Platform)
homm3_port_cpp(homm3_platform_tests)
add_test(NAME platform COMMAND homm3_platform_tests)

# Adventure-map camera and nearest-neighbor pointer transforms, no game data.
add_executable(homm3_map_zoom_tests map_zoom.cpp)
target_include_directories(homm3_map_zoom_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_map_zoom_tests)
add_test(NAME map_zoom COMMAND homm3_map_zoom_tests)

# Camera motion: elapsed-time trajectories, zoom anchors and tile bounds.
add_executable(homm3_map_motion_tests map_motion.cpp)
target_include_directories(homm3_map_motion_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_map_motion_tests)
add_test(NAME map_motion COMMAND homm3_map_motion_tests)

# Left-button map drag intent, mouse anchoring and bounded camera motion.
add_executable(homm3_map_drag_tests map_drag.cpp)
target_include_directories(homm3_map_drag_tests PRIVATE "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/include/ResourceManager")
homm3_port_cpp(homm3_map_drag_tests)
# message.h includes legacy struct.h with an intentionally unused parameter.
target_compile_options(homm3_map_drag_tests PRIVATE -Wno-unused-parameter)
add_test(NAME map_drag COMMAND homm3_map_drag_tests)

# Typed scenario exit (Load / Restart / Main Menu) and policy gates.
add_executable(homm3_battle_scenario_exit_tests battle_scenario_exit.cpp)
target_include_directories(homm3_battle_scenario_exit_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_battle_scenario_exit_tests)
add_test(NAME battle_scenario_exit COMMAND homm3_battle_scenario_exit_tests)

# Native minimap marker raster and clipping, independent of retail assets.
add_executable(homm3_radar_marker_tests radar_marker.cpp)
target_include_directories(homm3_radar_marker_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_radar_marker_tests)
add_test(NAME radar_marker COMMAND homm3_radar_marker_tests)

# Native front menu descriptors, stock action routing and independent hover.
add_executable(homm3_front_menu_tests front_menu.cpp)
target_include_directories(homm3_front_menu_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_front_menu_tests)
add_test(NAME front_menu COMMAND homm3_front_menu_tests)

# Graphics modal native layout and selection state, no retail assets needed.
add_executable(homm3_graphics_options_tests graphics_options.cpp)
target_include_directories(homm3_graphics_options_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_graphics_options_tests)
add_test(NAME graphics_options COMMAND homm3_graphics_options_tests)

add_executable(homm3_perf_report_tests perf_report.cpp)
homm3_port_cpp(homm3_perf_report_tests)
add_test(NAME perf_report COMMAND homm3_perf_report_tests)


# Actual EASU/RCAS GPU output against independent scalar FP64 math, with
# clamped border pixels and a resized intermediate. Skips if this Linux
# machine has no usable offscreen OpenGL ES renderer.
if(HOMM3_PLATFORM STREQUAL "Linux")
  add_executable(homm3_fsr_tests fsr.cpp)
  target_link_libraries(homm3_fsr_tests PRIVATE Platform)
  homm3_port_cpp(homm3_fsr_tests)
  add_test(NAME fsr COMMAND homm3_fsr_tests)
  set_tests_properties(fsr PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")

  # Real presentation backbuffer checks: raw GPU shaders and SDL-native
  # textures must coexist across every ordered live preview transition.
  add_executable(homm3_graphics_transitions_tests graphics_transitions.cpp)
  target_link_libraries(homm3_graphics_transitions_tests PRIVATE Platform)
  homm3_port_cpp(homm3_graphics_transitions_tests)
  add_test(NAME graphics_transitions_upscale COMMAND homm3_graphics_transitions_tests opengles2)
  add_test(NAME graphics_transitions_native COMMAND homm3_graphics_transitions_tests opengles2 native)
  add_test(NAME graphics_transitions_software COMMAND homm3_graphics_transitions_tests software)
  set_tests_properties(graphics_transitions_upscale graphics_transitions_native graphics_transitions_software
    PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")
  add_executable(homm3_battle_canvas_tests battle_canvas.cpp)
  target_link_libraries(homm3_battle_canvas_tests PRIVATE Platform)
  homm3_port_cpp(homm3_battle_canvas_tests)
  add_test(NAME battle_canvas_gles COMMAND homm3_battle_canvas_tests opengles2)
  add_test(NAME battle_canvas_gles_native COMMAND homm3_battle_canvas_tests opengles2 native)
  add_test(NAME battle_canvas_software COMMAND homm3_battle_canvas_tests software)
  add_test(NAME battle_canvas_recorded COMMAND homm3_battle_canvas_tests opengles2 recorded)
  add_test(NAME battle_canvas_auto COMMAND homm3_battle_canvas_tests software auto)
  set_tests_properties(battle_canvas_gles battle_canvas_gles_native battle_canvas_software battle_canvas_recorded battle_canvas_auto
    PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")

endif()

# The order of names and the absolute form of paths, as in the runtime that
# the original called.
add_executable(homm3_names names.cpp)
target_link_libraries(homm3_names PRIVATE Platform)
homm3_port_cpp(homm3_names)
add_test(NAME names COMMAND homm3_names)

# Deterministic battle selector parity and remaining-turn forecast.
add_executable(homm3_battle_queue_tests battle_queue.cpp)
target_include_directories(homm3_battle_queue_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_battle_queue_tests)
add_test(NAME battle_queue COMMAND homm3_battle_queue_tests)

# Battle opening cue is a nonblocking, independently mixed owned sample.
add_executable(homm3_battle_audio_tests battle_audio.cpp)
target_link_libraries(homm3_battle_audio_tests PRIVATE Platform)
homm3_port_cpp(homm3_battle_audio_tests)
add_test(NAME battle_audio COMMAND homm3_battle_audio_tests "${CMAKE_CURRENT_BINARY_DIR}/battle-audio")
add_test(NAME battle_audio_device COMMAND homm3_battle_audio_tests "${CMAKE_CURRENT_BINARY_DIR}/battle-audio-device" device)
set_tests_properties(battle_audio battle_audio_device PROPERTIES TIMEOUT 15)

# The delays between the player and the game, recording and not. They are
# real time, so no other test runs beside them.
add_executable(homm3_timing timing.cpp)
target_link_libraries(homm3_timing PRIVATE Platform)
homm3_port_cpp(homm3_timing)
foreach(way record plain)
  add_test(NAME timing_${way}
    COMMAND homm3_timing "${CMAKE_CURRENT_BINARY_DIR}/timing-${way}" ${way})
  set_tests_properties(timing_${way} PROPERTIES RUN_SERIAL TRUE TIMEOUT 120)
endforeach()

# The window on the host's own screen, for a person or a screenshot to
# judge. The test only opens it on SDL's dummy screen.
add_executable(homm3_window window.cpp)
target_link_libraries(homm3_window PRIVATE Platform)
homm3_port_cpp(homm3_window)
add_test(NAME window COMMAND homm3_window 0)
set_tests_properties(window PROPERTIES ENVIRONMENT SDL_VIDEODRIVER=dummy)

# Gamepads, with SDL's virtual ones.
add_executable(homm3_gamepad_tests gamepad.cpp)
target_link_libraries(homm3_gamepad_tests PRIVATE Platform)
homm3_port_cpp(homm3_gamepad_tests)
add_test(NAME gamepad COMMAND homm3_gamepad_tests)
set_tests_properties(gamepad PROPERTIES RUN_SERIAL TRUE)

add_executable(homm3_touch_tests touch.cpp)
target_link_libraries(homm3_touch_tests PRIVATE Platform)
homm3_port_cpp(homm3_touch_tests)
add_test(NAME touch COMMAND homm3_touch_tests)

# Whose saved games the Switch uses, with users of the test's own.
add_executable(homm3_profile_tests profile.cpp
  "${PROJECT_SOURCE_DIR}/src/Platform/Switch/Profile.cpp")
target_include_directories(homm3_profile_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/switch" "${PROJECT_SOURCE_DIR}/include")
homm3_port_cpp(homm3_profile_tests)
add_test(NAME profile COMMAND homm3_profile_tests)

# The text layer: double-byte characters, line breaking and messages.
add_executable(homm3_text_tests text.cpp)
homm3_game_cpp(homm3_text_tests)
target_link_libraries(homm3_text_tests PRIVATE ResourceManager zlib)
add_test(NAME text COMMAND homm3_text_tests)
add_executable(homm3_native_combat_skin_tests native_combat_skin.cpp)
homm3_game_cpp(homm3_native_combat_skin_tests)
target_link_libraries(homm3_native_combat_skin_tests PRIVATE ResourceManager zlib)
add_test(NAME native_combat_skin COMMAND homm3_native_combat_skin_tests)


# Every string the game shows is behind a code, and the tools of the
# languages catch what they are for (docs/localization.md).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Link ordinary game objects to an alternate synthetic battle fixture main.
# This avoids a separate copy of engine code or requiring retail assets.
if(HOMM3_PLATFORM STREQUAL "Linux" AND CMAKE_GENERATOR STREQUAL "Ninja")
  add_test(NAME battle_game_canvas COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/battle_range_test.py" "${CMAKE_BINARY_DIR}" battle_game_canvas.cpp)
  set_tests_properties(battle_game_canvas PROPERTIES TIMEOUT 120
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;SDL_RENDER_DRIVER=software;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")

  add_test(NAME battle_range COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/battle_range_test.py" "${PROJECT_BINARY_DIR}")
  set_tests_properties(battle_range PROPERTIES TIMEOUT 60)
  find_program(HOMM3_FFMPEG_TEST_CLI NAMES ffmpeg)
  if(HOMM3_FFMPEG_TEST_CLI)
    add_test(NAME battle_music_lifecycle COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/battle_range_test.py" "${PROJECT_BINARY_DIR}" battle_music_lifecycle.cpp)
    set_tests_properties(battle_music_lifecycle PROPERTIES TIMEOUT 90
      SKIP_RETURN_CODE 77)
  endif()
endif()
add_test(NAME messages
  COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tools/check_messages.py")
add_test(NAME language_tools
  COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tests/test_language_tools.py")
# With an installed game it also reads every map there.
add_test(NAME map_texts
  COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tests/test_map_texts.py" "${HOMM3_DATA}")

# The resource layer on an installed game, named by HOMM3_DATA. Both
# tests report themselves skipped when it is empty.
add_executable(homm3_resources resources.cpp)
homm3_game_cpp(homm3_resources)
target_link_libraries(homm3_resources PRIVATE ResourceManager zlib)
add_test(NAME resources COMMAND homm3_resources "${HOMM3_DATA}")
add_test(NAME resources_repeatable
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:homm3_resources>" "-DDATA=${HOMM3_DATA}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/repeatable.cmake")
set_tests_properties(resources PROPERTIES SKIP_RETURN_CODE 77)
set_tests_properties(resources_repeatable PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:")

# Every sound, movie, piece of music and picture of the installed game
# loads, checked against its own file and not against another run.
add_executable(homm3_assets assets.cpp)
homm3_game_cpp(homm3_assets)
target_link_libraries(homm3_assets PRIVATE ResourceManager zlib)
foreach(kind sounds movies music graphics)
  add_test(NAME assets_${kind} COMMAND homm3_assets ${kind} "${HOMM3_DATA}")
  set_tests_properties(assets_${kind} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1500)
endforeach()

# Every frame of every sprite of the installed game, drawn whole, mirrored
# and cut at every edge, against a renderer of the test's own.
add_executable(homm3_sprites sprites.cpp)
homm3_game_cpp(homm3_sprites)
target_link_libraries(homm3_sprites PRIVATE ResourceManager zlib)
add_test(NAME sprites COMMAND homm3_sprites "${HOMM3_DATA}")
set_tests_properties(sprites PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 3000)

# Names the offsets at which two saved games differ.
add_executable(homm3_compare_saves compare_saves.cpp)
target_include_directories(homm3_compare_saves PRIVATE "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/vendor/zlib-1.1.3")
target_link_libraries(homm3_compare_saves PRIVATE zlib)
homm3_port_cpp(homm3_compare_saves)

# The game on an installed copy, driven by the replays in replay/. It
# takes a few minutes of the processor's time and none of a display.
add_test(NAME gameplay
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:Heroes3>" "-DDATA=${HOMM3_DATA}"
          "-DCOMPARE_SAVES=$<TARGET_FILE:homm3_compare_saves>"
          "-DASSETS=$<TARGET_FILE:homm3_assets>"
          "-DREPLAYS=${CMAKE_CURRENT_SOURCE_DIR}/replay" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/gameplay"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/gameplay.cmake")
set_tests_properties(gameplay PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 3000)

# HOMM3_DIALOG_EFFECTS draws other shadows than these pictures have.
if(NOT HOMM3_DIALOG_EFFECTS)
# The scenes of the comparison with the original game (tests/feel), played
# by the port alone: its pictures against the hashes of those that were the
# original's, pixel for pixel. A replay has the original's 800 columns.
set(fixes "")
if(HOMM3_FIX_BUGS)
  set(fixes --fixes)
endif()
add_test(NAME pictures
  COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tests/feel/feel.py"
          --port "$<TARGET_FILE:Heroes3>" "--data=${HOMM3_DATA}"
          --work "${CMAKE_CURRENT_BINARY_DIR}/feel" check ${fixes})
set_tests_properties(pictures PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1500)

# The lists of scenarios and saved games on maps made by the test, against the
# hashes of the pictures in lists.txt.
add_test(NAME lists
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/lists.py"
          "--program=$<TARGET_FILE:Heroes3>" "--data=${HOMM3_DATA}"
          "--work=${CMAKE_CURRENT_BINARY_DIR}/lists")
set_tests_properties(lists PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 600)
endif()

# Every partial redraw against a complete one, through three fights, a walk,
# a town, the scrolling of both maps, nine numbered battles, three of them sieges, and the menus in
# English and in the packs of HOMM3_LANGUAGES.
add_test(NAME redraw
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:Heroes3>" "-DDATA=${HOMM3_DATA}"
          "-DREPLAYS=${CMAKE_CURRENT_SOURCE_DIR}/replay" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/redraw"
          "-DPACKS=${HOMM3_LANGUAGES}" "-DPYTHON=${Python3_EXECUTABLE}"
          "-DVIEW=608" "-DSCROLL=$<IF:$<BOOL:${HOMM3_FREE_MAP_SCROLL}>,free,$<IF:$<BOOL:${HOMM3_SMOOTH_MAP}>,smooth,squares>>"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/redraw.cmake")
set_tests_properties(redraw PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 5000)

if(HOMM3_WIDE_SCREEN)
# The same on a screen whose outermost columns are cut.
add_test(NAME redraw_wide
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:Heroes3>" "-DDATA=${HOMM3_DATA}"
          "-DREPLAYS=${CMAKE_CURRENT_SOURCE_DIR}/replay" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/redraw_wide"
          "-DPACKS=${HOMM3_LANGUAGES}" "-DPYTHON=${Python3_EXECUTABLE}"
          "-DVIEW=808" "-DWIDTH=1000" "-DSCROLL=$<IF:$<BOOL:${HOMM3_FREE_MAP_SCROLL}>,free,$<IF:$<BOOL:${HOMM3_SMOOTH_MAP}>,smooth,squares>>"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/redraw.cmake")
set_tests_properties(redraw_wide PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 5000)

# The same saved games from a screen of any width.
add_test(NAME widths
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:Heroes3>" "-DDATA=${HOMM3_DATA}"
          "-DREPLAYS=${CMAKE_CURRENT_SOURCE_DIR}/replay" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/widths"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/widths.cmake")
set_tests_properties(widths PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 3000)
endif()

# The language switch with the packs of HOMM3_LANGUAGES, a folder of
# packs made by tools/language_pack.py (docs/localization.md). Skipped
# without packs.
add_test(NAME language_packs
  COMMAND "${CMAKE_COMMAND}" "-DPYTHON=${Python3_EXECUTABLE}" "-DDATA=${HOMM3_DATA}"
          "-DPACKS=${HOMM3_LANGUAGES}" "-DTOOLS=${PROJECT_SOURCE_DIR}/tools"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/language_packs.cmake")
set_tests_properties(language_packs PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:")
add_test(NAME languages
  COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:Heroes3>" "-DDATA=${HOMM3_DATA}"
          "-DPACKS=${HOMM3_LANGUAGES}" "-DREPLAYS=${CMAKE_CURRENT_SOURCE_DIR}/replay"
          "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/languages"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/languages.cmake")
set_tests_properties(languages PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 3000)
add_test(NAME language_maps
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/maps.py"
          "--program=$<TARGET_FILE:Heroes3>" "--data=${HOMM3_DATA}" "--packs=${HOMM3_LANGUAGES}"
          "--work=${CMAKE_CURRENT_BINARY_DIR}/language_maps")
set_tests_properties(language_maps PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" TIMEOUT 3000)

# The sizes and offsets of the game's records: saved games and maps depend
# on Visual C++'s layout.
add_library(homm3_engine_types OBJECT "${PROJECT_SOURCE_DIR}/tests/engine_types.cpp"
  "${PROJECT_SOURCE_DIR}/tests/record_layouts.cpp")
homm3_game_cpp(homm3_engine_types)
include("${PROJECT_SOURCE_DIR}/tests/editor/resources.cmake")

include("${PROJECT_SOURCE_DIR}/tests/editor/campaign.cmake")

if(HOMM3_PLATFORM STREQUAL "Linux")
  add_executable(homm3_battle_panel_render_tests battle_panel_render.cpp)
  homm3_game_cpp(homm3_battle_panel_render_tests)
  target_link_libraries(homm3_battle_panel_render_tests PRIVATE ResourceManager Platform zlib)
  add_test(NAME battle_panel_render COMMAND homm3_battle_panel_render_tests)
  add_test(NAME battle_panel_render_fsr COMMAND homm3_battle_panel_render_tests fsr)
  set_tests_properties(battle_panel_render battle_panel_render_fsr PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")
endif()

if(HOMM3_PLATFORM STREQUAL "Linux")
  add_executable(homm3_battle_components_tests battle_components.cpp ../../src/Game/battlecomponents.cpp)
  homm3_game_cpp(homm3_battle_components_tests)
  target_link_libraries(homm3_battle_components_tests PRIVATE ResourceManager Platform zlib)
  add_test(NAME battle_components COMMAND homm3_battle_components_tests)
endif()
