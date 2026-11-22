if(TARGET CyVideoLab::FFmpeg)
    return()
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND NOT FFmpeg_ROOT AND NOT DEFINED ENV{FFmpeg_ROOT})
    pkg_check_modules(CYVIDEOLAB_FFMPEG QUIET IMPORTED_TARGET GLOBAL
        libavformat>=61 libavcodec>=61 libavutil>=59 libswscale>=8 libswresample>=5)
    if(TARGET PkgConfig::CYVIDEOLAB_FFMPEG)
        add_library(CyVideoLab::FFmpeg INTERFACE IMPORTED)
        target_link_libraries(CyVideoLab::FFmpeg INTERFACE PkgConfig::CYVIDEOLAB_FFMPEG)
        return()
    endif()
endif()

find_path(CYVIDEOLAB_FFMPEG_INCLUDE libavformat/avformat.h
    HINTS "${FFmpeg_ROOT}" "$ENV{FFmpeg_ROOT}" PATH_SUFFIXES include)
set(ffmpeg_libraries "")
foreach(component avformat avcodec avutil swscale swresample)
    find_library(CYVIDEOLAB_FFMPEG_${component} NAMES ${component}
        HINTS "${FFmpeg_ROOT}" "$ENV{FFmpeg_ROOT}" PATH_SUFFIXES lib)
    list(APPEND ffmpeg_libraries "${CYVIDEOLAB_FFMPEG_${component}}")
endforeach()

if(CYVIDEOLAB_FFMPEG_INCLUDE AND NOT ffmpeg_libraries MATCHES "-NOTFOUND")
    add_library(CyVideoLab::FFmpeg INTERFACE IMPORTED)
    target_include_directories(CyVideoLab::FFmpeg INTERFACE "${CYVIDEOLAB_FFMPEG_INCLUDE}")
    target_link_libraries(CyVideoLab::FFmpeg INTERFACE ${ffmpeg_libraries})
endif()
unset(ffmpeg_libraries)
