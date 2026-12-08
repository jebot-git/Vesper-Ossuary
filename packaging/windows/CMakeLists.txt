cmake_minimum_required(VERSION 3.20)
project(VesperWindows LANGUAGES C CXX)
if(NOT MINGW OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Configure with the Mecha Hack XR x64 LLVM-MinGW toolchain")
endif()

# Reuse the same OpenXR loader, SDL, GLEW and measured HRTF bank as Mecha Hack XR.
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(MECHA_HACK_XR_DIR "${root}/../Mecha-Hack-XR" CACHE PATH "Mecha Hack XR source")
set(MECHA_WINDOWS_BUILD "${MECHA_HACK_XR_DIR}/build-mecha-windows" CACHE PATH "Existing Mecha Windows Release build")
set(IRON_DEPS "${MECHA_HACK_XR_DIR}/../Iron-Soldier-XR/.deps/src" CACHE PATH "Portable dependency sources")
set(PNG_SOURCE_DIR "${root}/../fltk-vr/_deps/fltk-1.4.5/png" CACHE PATH "Configured libpng 1.6 source with pnglibconf.h")
set(b "${MECHA_WINDOWS_BUILD}")
set(d "${IRON_DEPS}")

set(png_sources png.c pngerror.c pngget.c pngmem.c pngpread.c pngread.c pngrio.c pngrtran.c pngrutil.c
    pngset.c pngtrans.c pngwio.c pngwrite.c pngwtran.c pngwutil.c)
list(TRANSFORM png_sources PREPEND "${PNG_SOURCE_DIR}/")
add_library(vesper_png STATIC ${png_sources})
target_include_directories(vesper_png PUBLIC "${PNG_SOURCE_DIR}" PRIVATE "${b}/deps/zlib" "${d}/zlib")
add_executable(dungeon_xr
    "${root}/native/md3.cpp" "${root}/native/controls_xr.cpp" "${root}/native/controls_scene.cpp"
    "${root}/native/xr_hand_input.cpp" "${root}/native/dungeon_audio.cpp")
target_compile_features(dungeon_xr PRIVATE cxx_std_20)
target_compile_definitions(dungeon_xr PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN GLEW_STATIC)
target_include_directories(dungeon_xr PRIVATE "${root}/native" "${MECHA_HACK_XR_DIR}/include"
    "${d}/opus/include" "${d}/json/include" "${d}/openxr/include" "${d}/glew/include" "${b}/deps/sdl2/include/SDL2" "${b}/deps/sdl2/include-config-release/SDL2")
target_link_libraries(dungeon_xr PRIVATE vesper_png "${b}/deps/opus/libopus.a" "${b}/libiron-spatial.a"
    "${b}/deps/jplspatial/Spatialization/libJPLSpatial.a" "${b}/libiron-mysofa.a"
    "${b}/deps/zlib/libzlibstatic.a" "${b}/deps/sdl2/libSDL2main.a"
    "${b}/deps/sdl2/libSDL2.dll.a" "${b}/deps/openxr/src/loader/libopenxr_loader.dll.a"
    "${b}/libiron-glew.a" opengl32 winmm imm32 version setupapi)
install(TARGETS dungeon_xr RUNTIME DESTINATION .)
install(FILES "${b}/deps/sdl2/SDL2.dll" "${b}/deps/openxr/src/loader/libopenxr_loader.dll"
    "${d}/llvm-mingw/x86_64-w64-mingw32/bin/libc++.dll"
    "${d}/llvm-mingw/x86_64-w64-mingw32/bin/libunwind.dll" DESTINATION .)
install(FILES "${d}/sdl2/LICENSE.txt" DESTINATION licenses RENAME SDL2.txt)
install(FILES "${d}/openxr/LICENSE" DESTINATION licenses RENAME OpenXR.txt)
install(FILES "${d}/glew/LICENSE.txt" DESTINATION licenses RENAME GLEW.txt)
install(FILES "${d}/llvm-mingw/LICENSE.TXT" DESTINATION licenses RENAME LLVM-MinGW.txt)
install(FILES "${PNG_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME libpng.txt)
install(FILES "${d}/opus/COPYING" DESTINATION licenses RENAME Opus.txt)
