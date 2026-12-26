cmake_minimum_required(VERSION 3.25)
project(SoSHub LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Debug info inside .obj: no shared mspdbsrv on which the compilers wait for each other.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(IxodesFlags)
# Manual map: the loader does not fill the CFG table, so the DLL needs no CFG checks.
list(REMOVE_ITEM _ix_c_hardening /guard:cf)
list(REMOVE_ITEM _ix_cxx_hardening /guard:cf)
list(FILTER _ix_hardening_link EXCLUDE REGEX "[gG][uU][aA][rR][dD]:")

# Manual map: the loader may not prepare TLS or register exception tables. So the code has neither
# thread_local nor throw/catch: exceptions are off, errors are returned as values.
# Thread-safe statics rely on TLS and are off too: every static belongs to one thread
# (hence the disabled warning C4640).
list(REMOVE_ITEM _ix_cxx_flags /w14640)
function(hub_mapper_friendly target)
  target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Zc:threadSafeInit- /EHs-c- /wd4577 /we4530>)
  target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
endfunction()

# Our code: every part has the same flags, so it is built once for both the DLL and the tests.
function(hub_target target)
  target_include_directories(${target} PUBLIC src)
  target_compile_definitions(${target} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_compile_options(${target} PRIVATE /utf-8)
  # A failed check names its file: without the folder of the project, which holds the name of the builder's account.
  cmake_path(NATIVE_PATH CMAKE_CURRENT_SOURCE_DIR root)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(${target} PRIVATE "/d1trimfile:${root}\\")
  endif()
  target_precompile_headers(${target} PRIVATE src/pch.hh)
  ix_apply_flags(${target})
  hub_mapper_friendly(${target})
endfunction()

add_library(vendor STATIC
  vendor/imgui/imgui.cpp vendor/imgui/imgui_draw.cpp vendor/imgui/imgui_tables.cpp vendor/imgui/imgui_widgets.cpp
  vendor/imgui/backends/imgui_impl_dx12.cpp src/ui/imgui_context.cc
  vendor/minhook/src/buffer.c vendor/minhook/src/hook.c vendor/minhook/src/trampoline.c
  vendor/minhook/src/hde/hde64.c)
target_include_directories(vendor SYSTEM PUBLIC vendor/imgui vendor/minhook/include)
target_include_directories(vendor PUBLIC src)
# The overlay needs no clipboard, IME or opening of links: fewer imports and system calls.
target_compile_definitions(vendor PUBLIC IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS
  IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS IMGUI_USER_CONFIG="ui/imgui_config.hh")
hub_mapper_friendly(vendor)

# Texts of every language. The tool checks the files and turns them into tables; Language in
# src/i18n/language.hh lists the languages in the same order.
add_executable(make_locales tools/make_locales.cc tools/locale_table.cc)
target_compile_features(make_locales PRIVATE cxx_std_20)
target_compile_options(make_locales PRIVATE /utf-8)
ix_apply_flags(make_locales)
hub_mapper_friendly(make_locales)
set(locale_files locales/en.txt locales/uk.txt locales/de-CH.txt)
list(TRANSFORM locale_files PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE locale_paths)
set(locale_output ${CMAKE_CURRENT_BINARY_DIR}/generated/i18n)
file(MAKE_DIRECTORY ${locale_output})
add_custom_command(OUTPUT ${locale_output}/keys.hh ${locale_output}/tables.cc
  COMMAND make_locales ${locale_output}/keys.hh ${locale_output}/tables.cc ${locale_files}
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  DEPENDS make_locales ${locale_paths} VERBATIM)
add_library(hub_i18n STATIC src/i18n/translator.cc src/i18n/problem.cc ${locale_output}/tables.cc ${locale_output}/keys.hh)
hub_target(hub_i18n)
target_include_directories(hub_i18n PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)

# The shaders become arrays of bytes in a header. dxc comes with the Windows SDK and signs them: without the signature the
# graphics card of a player would not take them.
file(GLOB sdk_tools LIST_DIRECTORIES true "C:/Program Files (x86)/Windows Kits/10/bin/10.*/x64")
list(SORT sdk_tools COMPARE NATURAL ORDER DESCENDING)
find_program(DXC dxc HINTS ${sdk_tools} REQUIRED)
set(shader_output ${CMAKE_CURRENT_BINARY_DIR}/generated/compiled)
file(MAKE_DIRECTORY ${shader_output})
set(shader_headers)
# hub_shader(<file> <name of the array> <profile> <name of the header> [options])
function(hub_shader source array profile header)
  set(output ${shader_output}/${header}.hh)
  add_custom_command(OUTPUT ${output}
    COMMAND ${DXC} -nologo -WX -T ${profile} -E main ${ARGN} -Qstrip_debug -Qstrip_reflect -Vn ${array} -Fh ${output} ${source}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${source} ${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/coat_look.hlsli
            ${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/coat_sample.hlsli VERBATIM)
  set(shader_headers ${shader_headers} ${output} PARENT_SCOPE)
endfunction()
hub_shader(src/shaders/coat_body_ps.hlsl kCoatBody ps_6_0 coat_body_ps)
hub_shader(src/shaders/coat_body_ps.hlsl kCoatBodyWire ps_6_1 coat_body_wire_ps -D WIRE)
hub_shader(src/shaders/coat_open_ps.hlsl kCoatOpen ps_6_0 coat_open_ps)
hub_shader(src/shaders/coat_show_ps.hlsl kCoatShow ps_6_0 coat_show_ps)
hub_shader(src/shaders/coat_sample.hlsl kCoatSample ps_6_0 coat_sample_ps)
hub_shader(src/shaders/coat_sample.hlsl kCoatSampleCorners vs_6_0 coat_sample_vs -D VERTEX)
add_custom_target(hub_shaders DEPENDS ${shader_headers})

# Pure logic without Windows and the engine.
add_library(hub_logic STATIC src/game/eyes.cc src/game/coat_numbers.cc src/radar/body_box.cc src/util/png.cc src/story/endings.cc src/story/plan.cc src/story/jump.cc src/radar/building.cc src/radar/door_leaf.cc src/radar/doorway_fit.cc src/radar/doorways.cc src/radar/floor_grid.cc src/radar/floor_map.cc src/radar/floor_plan.cc src/radar/landing.cc src/radar/path_grid.cc src/radar/room_outline.cc src/radar/navigator.cc src/radar/photos.cc src/radar/projection.cc src/radar/ways.cc
  src/radar/route.cc src/app/preferences_file.cc)
hub_target(hub_logic)
target_link_libraries(hub_logic PUBLIC hub_i18n)

add_library(hub_ui STATIC
  src/ui/window.cc src/ui/skin.cc src/ui/ornament.cc src/ui/context.cc src/ui/fonts_generated.cc src/ui/floor_pictures.cc src/ui/map_view.cc
  src/ui/art.cc src/ui/art_generated.cc src/ui/look.cc src/ui/frame.cc src/ui/ritual_scene.cc src/ui/thing_art.cc src/ui/coat_art.cc src/ui/sight_view.cc src/ui/mark_layer.cc src/ui/radar_view.cc src/ui/hud.cc
  src/ui/tasks_page.cc src/ui/circle_page.cc src/ui/map_page.cc src/ui/radar_page.cc src/ui/sight_page.cc src/ui/marks_page.cc src/ui/cheats_page.cc src/ui/run_page.cc src/ui/level_signs.cc
  src/ui/settings_page.cc)
hub_target(hub_ui)
target_link_libraries(hub_ui PUBLIC hub_logic vendor)

add_library(SoSHub SHARED
  src/platform/entry_win32.cc src/platform/game_window_win32.cc src/platform/imgui_input_win32.cc src/platform/keyboard_win32.cc
  src/platform/log_win32.cc src/platform/overlay_dx12_win32.cc src/platform/coat_pipelines_win32.cc src/platform/coat_layer_win32.cc src/platform/coat_sample_win32.cc src/platform/coat_nets.cc src/platform/coat_nets_generated.cc src/platform/code_hook_win32.cc src/platform/renderer_dx12_win32.cc src/platform/game_cursor.cc
  src/platform/process_memory_win32.cc src/platform/dxgi_win32.cc src/platform/system_library_win32.cc src/platform/unicode_win32.cc
  src/platform/user_language_win32.cc
  src/engine/call.cc src/engine/object.cc src/engine/record.cc src/engine/silence.cc src/engine/world.cc src/engine/frame_end.cc src/engine/canvas.cc
  src/game/state_reader.cc src/game/door_reader.cc src/game/peace.cc src/game/cheats_engine.cc src/game/map_camera.cc src/game/building_reader.cc
  src/game/nav_mesh_reader.cc src/game/sight_reader.cc src/game/glow.cc src/game/jumper.cc
  src/app/hub.cc)
hub_target(SoSHub)
target_link_libraries(SoSHub PRIVATE hub_ui)
target_include_directories(SoSHub PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_dependencies(SoSHub hub_shaders)
# Compilation is incremental, linking is full: incremental linking adds a jump table to the DLL.
# Only the name of the .pdb goes into the DLL, not its path with the name of the builder's account.
target_link_options(SoSHub PRIVATE /GUARD:NO /INCREMENTAL:NO /OPT:REF /OPT:ICF /PDBALTPATH:SoSHub.pdb)

enable_testing()
add_executable(hub_tests tests/main.cc tests/endings_test.cc tests/radar_test.cc tests/path_test.cc tests/coat_test.cc tests/preferences_test.cc tests/util_test.cc
  tests/game_cursor_test.cc tests/locales_test.cc tests/look_test.cc tests/ui_test.cc tools/locale_table.cc src/platform/game_cursor.cc src/platform/coat_nets.cc src/platform/coat_nets_generated.cc)
hub_target(hub_tests)
target_include_directories(hub_tests PRIVATE tools)
target_link_libraries(hub_tests PRIVATE hub_ui)
# The slow suites run beside the others.
add_test(NAME hub_tests COMMAND hub_tests not paths ui ui_states ui_jumps ui_cursor ui_cursor_rest)
add_test(NAME hub_tests_paths COMMAND hub_tests paths)
add_test(NAME hub_tests_ui COMMAND hub_tests ui)
add_test(NAME hub_tests_ui_states COMMAND hub_tests ui_states)
add_test(NAME hub_tests_ui_jumps COMMAND hub_tests ui_jumps)
add_test(NAME hub_tests_ui_cursor COMMAND hub_tests ui_cursor)
add_test(NAME hub_tests_ui_cursor_rest COMMAND hub_tests ui_cursor_rest)
# The ASan library is next to the compiler: this way the test finds it outside of the developer console too.
cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH compiler_directory)
set_tests_properties(hub_tests hub_tests_paths hub_tests_ui hub_tests_ui_states hub_tests_ui_jumps hub_tests_ui_cursor hub_tests_ui_cursor_rest PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${compiler_directory}")

add_test(NAME no_exceptions
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/no_exceptions.cmake)

# The finished DLL: only kernel32 and user32 in the imports, no TLS. Otherwise a simple manual mapper cannot load it.
# A sanitizer adds its own library to the DLL, such a build is not mapped.
if(NOT IX_SANITIZER AND NOT CMAKE_CXX_FLAGS MATCHES "sanitize")
  add_executable(image_test tests/image_test.cc)
  hub_target(image_test)
  add_test(NAME image_test COMMAND image_test $<TARGET_FILE:SoSHub>)
endif()

# The layer with the coats on the software graphics card, drawn by a stand-in for the game.
set(shader_headers)
foreach(kind IN ITEMS BODY OPEN SOLID CANVAS)
  string(TOLOWER ${kind} name)
  hub_shader(tests/like_the_game.hlsl kGame_${name}_vs vs_6_0 test_${name}_vs -D ${kind} -D VERTEX)
  hub_shader(tests/like_the_game.hlsl kGame_${name}_ps ps_6_0 test_${name}_ps -D ${kind})
endforeach()
add_custom_target(test_shaders DEPENDS ${shader_headers})
add_executable(coat_layer_test tests/coat_layer_test.cc src/platform/coat_pipelines_win32.cc src/platform/coat_layer_win32.cc
  src/platform/code_hook_win32.cc src/platform/system_library_win32.cc)
hub_target(coat_layer_test)
target_include_directories(coat_layer_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(coat_layer_test PRIVATE vendor)
add_dependencies(coat_layer_test hub_shaders test_shaders)
add_test(NAME coat_layer_test COMMAND coat_layer_test)
set_tests_properties(coat_layer_test PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${compiler_directory}")

# The interface without the game, to check by eye: pictures of every page. Built only on request: build.cmd ui_preview
add_executable(ui_preview EXCLUDE_FROM_ALL tests/ui_preview.cc)
hub_target(ui_preview)
target_link_libraries(ui_preview PRIVATE hub_ui)
