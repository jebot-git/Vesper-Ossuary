# Reuse the arm64 Mecha Quest engine and its embedded KEMAR bank.
set(vesper_audio_archives
    "${MECHA_QUEST_BUILD_DIR}/deps/opus/libopus.a"
    "${MECHA_QUEST_BUILD_DIR}/libiron-spatial.a"
    "${MECHA_QUEST_BUILD_DIR}/deps/jplspatial/Spatialization/libJPLSpatial.a"
    "${MECHA_QUEST_BUILD_DIR}/libiron-mysofa.a")
foreach(archive IN LISTS vesper_audio_archives)
    if(NOT EXISTS "${archive}")
        message(FATAL_ERROR "Missing Quest audio library: ${archive}")
    endif()
endforeach()
add_library(vesper_android_audio STATIC "${CMAKE_CURRENT_LIST_DIR}/../dungeon_audio.cpp")
target_include_directories(vesper_android_audio PRIVATE "${IRON_DEPS}/opus/include")
target_compile_features(vesper_android_audio PUBLIC cxx_std_20)
target_link_libraries(vesper_android_audio PUBLIC vesper_player PRIVATE
    SDL2::SDL2 ${vesper_audio_archives} z m)
