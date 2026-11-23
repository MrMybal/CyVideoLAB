add_executable(cyvideolab_validation main.cpp evaluate.cpp reliability.cpp)
target_link_libraries(cyvideolab_validation PRIVATE CyVideoLab::CyVideoLab)
target_include_directories(cyvideolab_validation PRIVATE "${PROJECT_SOURCE_DIR}/third_party/nlohmann")
if(MINGW)
    target_link_options(cyvideolab_validation PRIVATE -municode)
endif()
install(TARGETS cyvideolab_validation RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

find_program(CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE ffmpeg HINTS "${FFmpeg_ROOT}/bin" "$ENV{FFmpeg_ROOT}/bin")
set(CYVIDEOLAB_REFERENCE_MEDIA "${CMAKE_CURRENT_BINARY_DIR}/reference-media" CACHE PATH
    "Directory for the three public-domain corpus inputs")
set(corpus_output "${CMAKE_CURRENT_BINARY_DIR}/corpus")
add_custom_target(cyvideolab_reference_media
    COMMAND "${CMAKE_COMMAND}" "-DOutput=${CYVIDEOLAB_REFERENCE_MEDIA}" -P "${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake"
    VERBATIM)
if(CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE)
    add_custom_target(cyvideolab_corpus
        COMMAND "${CMAKE_COMMAND}" "-DFFmpeg=${CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE}"
            "-DOutput=${corpus_output}" "-DReference=${CYVIDEOLAB_REFERENCE_MEDIA}"
            "-DValidator=$<TARGET_FILE:cyvideolab_validation>" -P "${CMAKE_CURRENT_SOURCE_DIR}/generate.cmake"
        DEPENDS cyvideolab_validation
        VERBATIM)
endif()

if(CYVIDEOLAB_TESTS AND CYVIDEOLAB_FFMPEG_EXECUTABLE)
    set(test_media "${PROJECT_BINARY_DIR}/tests/media")
    add_test(NAME cyvideolab.validation COMMAND "${CMAKE_COMMAND}" "-DValidator=$<TARGET_FILE:cyvideolab_validation>"
        "-DMedia=${test_media}" "-DOutput=${CMAKE_CURRENT_BINARY_DIR}/test-report"
        "-DOpticalFlow=${CYVIDEOLAB_OPTICAL_FLOW}" -P "${CMAKE_CURRENT_SOURCE_DIR}/test-report.cmake")
    set_tests_properties(cyvideolab.validation PROPERTIES FIXTURES_REQUIRED video_files)
endif()
