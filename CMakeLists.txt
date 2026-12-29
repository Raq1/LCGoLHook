cmake_minimum_required(VERSION 3.25)
project(LCGoLHook LANGUAGES C CXX)

# LCGoLHook: a mod menu for Lara Croft and the Guardian of Light (lcgol.exe, 32-bit, Direct3D 9). Configure for Win32:
#   cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
# The game loads version.dll (an import of lcgol.exe) from its own folder first: ours passes every call on to Windows' own
# and loads LCGoLHook.asi beside it.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "LCGoLHook is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Every library is in third_party\ (Dear ImGui 1.92.2b with its Direct3D 9 backend, MinHook 1.3.4): no network needed.
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
set(MINHOOK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minhook")
add_library(minhook STATIC
  ${MINHOOK_DIR}/src/buffer.c
  ${MINHOOK_DIR}/src/hook.c
  ${MINHOOK_DIR}/src/trampoline.c
  ${MINHOOK_DIR}/src/hde/hde32.c
)
target_include_directories(minhook PUBLIC ${MINHOOK_DIR}/include)
target_include_directories(minhook PRIVATE ${MINHOOK_DIR}/src ${MINHOOK_DIR}/src/hde)
if(MSVC)
  target_compile_options(minhook PRIVATE /W0)
endif()

# version.dll: the loader
add_library(version SHARED bootstrap/version_proxy.cpp bootstrap/version.def)
set_target_properties(version PROPERTIES OUTPUT_NAME "version" PREFIX "" SUFFIX ".dll")
target_compile_definitions(version PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
add_custom_command(TARGET version POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:version> ${CMAKE_SOURCE_DIR}/package/version.dll)

# LCGoLHook.asi
add_library(lcgolhook SHARED
  src/dllmain.cpp
  src/log.cpp
  src/crash.cpp
  src/game.cpp
  src/settings.cpp
  src/engine.cpp
  src/display.cpp
  src/input.cpp
  src/features.cpp
  src/character.cpp
  src/objects.cpp
  src/birth.cpp
  src/rings.cpp
  src/unseen.cpp
  src/gear.cpp
  src/intro.cpp
  src/loading.cpp
  src/third_person.cpp
  src/overlay.cpp
  src/ui.cpp
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
  ${IMGUI_DIR}/backends/imgui_impl_dx9.cpp
)
set_target_properties(lcgolhook PROPERTIES OUTPUT_NAME "LCGoLHook" PREFIX "" SUFFIX ".asi")
target_include_directories(lcgolhook PRIVATE src ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_compile_definitions(lcgolhook PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
if(MSVC)
  target_compile_options(lcgolhook PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W3 /EHsc /permissive- /utf-8> /Zi)
  # (its symbols stay in build\: they turn the crash lines of LCGoLHook.log into source lines)
  target_link_options(lcgolhook PRIVATE /DEBUG /OPT:REF /OPT:ICF /INCREMENTAL:NO /PDBALTPATH:LCGoLHook.pdb)
endif()
target_link_libraries(lcgolhook PRIVATE minhook)
add_custom_command(TARGET lcgolhook POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:lcgolhook> ${CMAKE_SOURCE_DIR}/package/LCGoLHook.asi)
