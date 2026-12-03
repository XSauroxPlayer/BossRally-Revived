cmake_minimum_required(VERSION 3.24)
project(bossrally_wrapper C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Our own DirectDraw + Direct3D 5 and the game patches: the ddraw.dll that goes next to BRD3D.dll.
add_library(ddraw SHARED src/dd_main.c src/game.c src/cdaudio.c src/ddraw.c src/surface.c src/d3d.c src/raster.c src/gpu.c
            src/present.c src/input.c src/log.c src/hook.c src/impl.def)
set_target_properties(ddraw PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ddraw ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ddraw)
target_compile_definitions(ddraw PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(ddraw PRIVATE /W3 /utf-8 /fp:fast)
target_link_libraries(ddraw PRIVATE dxguid psapi d3d11 winmm)

# Diagnostic proxy: logs every DirectDraw / Direct3D call and passes it to the system ddraw.dll.
add_library(ddraw_logger SHARED src/logger_main.c src/hook.c src/log.c src/ddraw.def)
set_target_properties(ddraw_logger PROPERTIES OUTPUT_NAME ddraw RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/logger ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/logger)
target_compile_definitions(ddraw_logger PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(ddraw_logger PRIVATE /W3 /utf-8)
target_link_libraries(ddraw_logger PRIVATE dxguid psapi)

# BossRally.exe: loads BRD3D.dll (the game) and calls its RallyMain, as the original BRally.exe did.
add_executable(launcher WIN32 ../launcher/launcher.c ../launcher/launcher.manifest)
set_target_properties(launcher PROPERTIES OUTPUT_NAME BossRally RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/launcher)
target_compile_definitions(launcher PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(launcher PRIVATE /W3 /utf-8)
target_link_libraries(launcher PRIVATE winmm)
