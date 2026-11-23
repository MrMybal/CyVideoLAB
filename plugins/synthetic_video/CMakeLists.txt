# Experimental synthetic-video indicator (D3 on the CLIP encoder of the face-swap model). It needs
# LibTorch, so it follows CYVIDEOLAB_FACE_SWAP.
add_library(cyvideolab_synthetic_video MODULE synthetic_video.cpp)
target_link_libraries(cyvideolab_synthetic_video PRIVATE CyVideoLab::CyVideoLab opencv_core opencv_imgproc ${TORCH_LIBRARIES})
target_include_directories(cyvideolab_synthetic_video PRIVATE "${PROJECT_SOURCE_DIR}/third_party/picosha2")
target_compile_features(cyvideolab_synthetic_video PRIVATE cxx_std_20)
set_target_properties(cyvideolab_synthetic_video PROPERTIES CXX_EXTENSIONS OFF PREFIX "")
if(MSVC)
    target_compile_options(cyvideolab_synthetic_video PRIVATE /utf-8 /W4 /permissive-)
else()
    target_compile_options(cyvideolab_synthetic_video PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Experimental: on the videos-test corpus its score did not separate generated from camera footage
# (see desktop/reliability.json notes), so it is not installed with the application. Load it
# explicitly with --plugin to study it.
