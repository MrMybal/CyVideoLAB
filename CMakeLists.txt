cmake_minimum_required(VERSION 3.23)
project(CyVideoLab VERSION 0.2.4 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
option(CYVIDEOLAB_OPTICAL_FLOW "Build the OpenCV optical-flow module" ON)
option(CYVIDEOLAB_FACE_DETECTION "Build the OpenCV YuNet face detection module" ON)
option(CYVIDEOLAB_LIP_SYNC "Build lip-motion synchronization with Face Mesh" ${CYVIDEOLAB_FACE_DETECTION})
option(CYVIDEOLAB_FACE_SWAP "Build the LibTorch face manipulation classifier" OFF)
option(CYVIDEOLAB_HTTPS "Build the libcurl model download transport" ON)
option(CYVIDEOLAB_TESTS "Build CyVideoLab tests" ${PROJECT_IS_TOP_LEVEL})
option(CYVIDEOLAB_VALIDATION "Build the corpus and report command-line tool" ${PROJECT_IS_TOP_LEVEL})
option(CYVIDEOLAB_CYUI "Build the embeddable CyUI components" OFF)
option(CYVIDEOLAB_DESKTOP "Build the CyUI forensic video player" OFF)
option(CYVIDEOLAB_MCP "Enable the desktop application's CyMCPSDK MCP stdio server" ON)
option(CYVIDEOLAB_CHAT "Enable the desktop application's CyMCPSDK integrated chat" ON)
option(CYVIDEOLAB_CODE_MODE "Build embedded CyMCP::CodeMode (enabled by default at runtime)" ON)

include(cmake/ResolveFFmpeg.cmake)
if(NOT TARGET CyVideoLab::FFmpeg)
    message(FATAL_ERROR "FFmpeg 7 or newer development libraries required. Set FFmpeg_ROOT or use pkg-config.")
endif()
if((CYVIDEOLAB_LIP_SYNC OR CYVIDEOLAB_FACE_SWAP) AND NOT CYVIDEOLAB_FACE_DETECTION)
    message(FATAL_ERROR "Lip-sync and face-swap require CYVIDEOLAB_FACE_DETECTION.")
endif()
set(cyvideolab_opencv_components "")
if(CYVIDEOLAB_OPTICAL_FLOW OR CYVIDEOLAB_FACE_DETECTION)
    list(APPEND cyvideolab_opencv_components core imgproc)
    if(CYVIDEOLAB_OPTICAL_FLOW)
        list(APPEND cyvideolab_opencv_components video)
    endif()
    if(CYVIDEOLAB_FACE_DETECTION)
        list(APPEND cyvideolab_opencv_components objdetect)
    endif()
    if(CYVIDEOLAB_LIP_SYNC)
        list(APPEND cyvideolab_opencv_components dnn)
    endif()
    find_package(OpenCV 4.8 REQUIRED COMPONENTS ${cyvideolab_opencv_components})
endif()
if(CYVIDEOLAB_FACE_SWAP)
    find_package(Torch 2.5 REQUIRED)
endif()
if(CYVIDEOLAB_HTTPS)
    find_package(CURL 7.85 REQUIRED)
endif()

add_library(CyVideoLab STATIC
    src/compression.cpp
    src/container.cpp
    src/media.cpp
    src/models.cpp
    src/plugin.cpp
    src/report.cpp
    src/report_reader.cpp
    src/signals.cpp
    src/timeline.cpp
)
add_library(CyVideoLab::CyVideoLab ALIAS CyVideoLab)
target_compile_features(CyVideoLab PUBLIC cxx_std_20)
set_target_properties(CyVideoLab PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_include_directories(CyVideoLab
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
           $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE third_party/picosha2 third_party/nlohmann
)
target_link_libraries(CyVideoLab PRIVATE CyVideoLab::FFmpeg ${CMAKE_DL_LIBS})
if(CYVIDEOLAB_OPTICAL_FLOW)
    target_sources(CyVideoLab PRIVATE src/motion.cpp src/object_removal.cpp)
    target_link_libraries(CyVideoLab PRIVATE opencv_core opencv_video opencv_imgproc)
endif()
if(CYVIDEOLAB_LIP_SYNC)
    target_sources(CyVideoLab PRIVATE src/lip_sync.cpp)
    target_link_libraries(CyVideoLab PRIVATE opencv_dnn)
endif()
if(CYVIDEOLAB_FACE_SWAP)
    target_sources(CyVideoLab PRIVATE src/face_swap.cpp)
    target_link_libraries(CyVideoLab PRIVATE ${TORCH_LIBRARIES})
    separate_arguments(cyvideolab_torch_flags NATIVE_COMMAND "${TORCH_CXX_FLAGS}")
    target_compile_options(CyVideoLab PUBLIC ${cyvideolab_torch_flags})
endif()
if(CYVIDEOLAB_FACE_DETECTION)
    target_sources(CyVideoLab PRIVATE src/faces.cpp)
    target_link_libraries(CyVideoLab PRIVATE opencv_core opencv_imgproc opencv_objdetect)
endif()
if(CYVIDEOLAB_HTTPS)
    target_sources(CyVideoLab PRIVATE src/download.cpp)
    target_link_libraries(CyVideoLab PRIVATE CURL::libcurl)
endif()
target_compile_definitions(CyVideoLab PUBLIC
    CYVIDEOLAB_HAS_OPTICAL_FLOW=$<BOOL:${CYVIDEOLAB_OPTICAL_FLOW}>
    CYVIDEOLAB_HAS_FACE_DETECTION=$<BOOL:${CYVIDEOLAB_FACE_DETECTION}>
    CYVIDEOLAB_HAS_LIP_SYNC=$<BOOL:${CYVIDEOLAB_LIP_SYNC}>
    CYVIDEOLAB_HAS_FACE_SWAP=$<BOOL:${CYVIDEOLAB_FACE_SWAP}>
    CYVIDEOLAB_HAS_HTTPS=$<BOOL:${CYVIDEOLAB_HTTPS}>)
target_compile_definitions(CyVideoLab PRIVATE CYVIDEOLAB_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(CyVideoLab PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(CyVideoLab PRIVATE -Wall -Wextra -Wpedantic)
endif()

set(config_destination "${CMAKE_INSTALL_LIBDIR}/cmake/CyVideoLab")
install(TARGETS CyVideoLab EXPORT CyVideoLabTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVideoLab")
install(FILES schema/forensic-report.schema.json DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVideoLab")
install(FILES third_party/picosha2/LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVideoLab" RENAME PicoSHA2-LICENSE)
install(FILES third_party/nlohmann/LICENSE.MIT DESTINATION "${CMAKE_INSTALL_DATADIR}/CyVideoLab" RENAME nlohmann-json-LICENSE)
install(EXPORT CyVideoLabTargets NAMESPACE CyVideoLab:: DESTINATION "${config_destination}")
configure_package_config_file(cmake/CyVideoLabConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/CyVideoLabConfig.cmake"
    INSTALL_DESTINATION "${config_destination}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/CyVideoLabConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion)
install(FILES cmake/ResolveFFmpeg.cmake
    "${CMAKE_CURRENT_BINARY_DIR}/CyVideoLabConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CyVideoLabConfigVersion.cmake"
    DESTINATION "${config_destination}")

add_subdirectory(examples/source_duration EXCLUDE_FROM_ALL)

if(CYVIDEOLAB_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(CYVIDEOLAB_VALIDATION)
    add_subdirectory(validation)
endif()
if(CYVIDEOLAB_CYUI OR CYVIDEOLAB_DESKTOP)
    add_subdirectory(ui)
endif()
if(CYVIDEOLAB_DESKTOP)
    add_subdirectory(desktop)
    if(CYVIDEOLAB_FACE_SWAP)
        add_subdirectory(plugins/synthetic_video)
    endif()
endif()
