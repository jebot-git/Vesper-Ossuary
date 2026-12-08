# Build only the original engine's binaural renderer and its measured filter bank.
find_path(VESPER_IRON_DEPS jplspatial/CMakeLists.txt
    HINTS "${MECHA_HACK_XR_DIR}/.deps/src" "${MECHA_HACK_XR_DIR}/../Iron-Soldier-XR/.deps/src"
    DOC "Mecha portable dependency source root (jplspatial and libmysofa)" REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(ZLIB REQUIRED)
find_path(OPUS_INCLUDE_DIR opus.h PATH_SUFFIXES opus REQUIRED)
find_library(OPUS_LIBRARY NAMES opus libopus.so.0 REQUIRED)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(BUILD_TESTS OFF)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_STATIC_LIBS ON)
set(JPL_ENABLE_AVX2_FMA OFF)
set(JPL_ENABLE_IPO OFF)
add_subdirectory("${VESPER_IRON_DEPS}/jplspatial" jpl EXCLUDE_FROM_ALL)
target_compile_definitions(JPLSpatial PUBLIC JPL_NO_FORCE_INLINE)
add_subdirectory("${VESPER_IRON_DEPS}/libmysofa" mysofa EXCLUDE_FROM_ALL)

set(hrtf "${MECHA_HACK_XR_DIR}/data/hrtf")
set(embed "${MECHA_HACK_XR_DIR}/tools/embed_hrtf.py")
set(bank "${CMAKE_CURRENT_BINARY_DIR}/kemar.cpp")
add_custom_command(OUTPUT "${bank}"
    COMMAND "${Python3_EXECUTABLE}" "${embed}" "${hrtf}/kemar-48k.bin.z" "${hrtf}/manifest.json" "${bank}"
    DEPENDS "${embed}" "${hrtf}/kemar-48k.bin.z" "${hrtf}/manifest.json" VERBATIM)
add_library(vesper_audio STATIC ../dungeon_audio.cpp "${MECHA_HACK_XR_DIR}/src/spatial_audio.cpp" "${bank}")
target_include_directories(vesper_audio PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mysofa/src" "${OPUS_INCLUDE_DIR}")
target_compile_features(vesper_audio PUBLIC cxx_std_20)
target_link_libraries(vesper_audio PUBLIC vesper_player PRIVATE SDL2::SDL2 JPL::Spatial mysofa-static ZLIB::ZLIB "${OPUS_LIBRARY}")
