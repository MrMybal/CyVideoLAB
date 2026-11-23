set(CYVIDEOLAB_SDL3_SOURCE_DIR "" CACHE PATH "SDL3 source checkout, when no SDL3 package is available")
set(backends "${CYVIDEOLAB_CYUI_SOURCE_DIR}/third_party/imgui-sdl3")
if(NOT EXISTS "${backends}/imgui_impl_sdl3.cpp")
    message(FATAL_ERROR "The desktop example needs CyUI's SDL backends. Set CYVIDEOLAB_CYUI_SOURCE_DIR.")
endif()

find_package(SDL3 3.4 CONFIG QUIET)
if(NOT TARGET SDL3::SDL3)
    if(NOT EXISTS "${CYVIDEOLAB_SDL3_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Install SDL3 3.4 or set CYVIDEOLAB_SDL3_SOURCE_DIR")
    endif()
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(SDL_TESTS OFF)
    set(SDL_EXAMPLES OFF)
    add_subdirectory("${CYVIDEOLAB_SDL3_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL)
endif()
add_executable(cyvideolab_desktop main.cpp app.cpp pages.cpp pages_lab.cpp report_html.cpp locale.cpp inspection.cpp
    frame_lab.cpp audio_lab.cpp case_file.cpp image_io.cpp player.cpp report_view.cpp
    "${backends}/imgui_impl_sdl3.cpp" "${backends}/imgui_impl_sdlrenderer3.cpp")
target_include_directories(cyvideolab_desktop PRIVATE "${backends}" "${PROJECT_SOURCE_DIR}/third_party/nlohmann"
    "${PROJECT_SOURCE_DIR}/third_party/picosha2")
target_link_libraries(cyvideolab_desktop PRIVATE CyVideoLab::CyUI CyUI::Plots SDL3::SDL3)
file(RELATIVE_PATH desktop_manual_from_bin "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_PREFIX}/Documentation")
target_compile_definitions(cyvideolab_desktop PRIVATE CYVIDEOLAB_DESKTOP_MANUAL_DIR="${desktop_manual_from_bin}")
add_custom_target(cyvideolab_desktop_manual
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/Documentation" "$<TARGET_FILE_DIR:cyvideolab_desktop>/Documentation"
    VERBATIM)
add_dependencies(cyvideolab_desktop cyvideolab_desktop_manual)
# Measured detector reliability on videos-test (cyvideolab_validation reliability), shown in the app.
add_custom_command(TARGET cyvideolab_desktop POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/reliability.json" "$<TARGET_FILE_DIR:cyvideolab_desktop>/reliability.json")
install(FILES reliability.json DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/Documentation/" DESTINATION Documentation COMPONENT Desktop)
if(CYVIDEOLAB_MCP OR CYVIDEOLAB_CHAT)
    set(cytools_version 0.14.1)
    set(cymcp_version 0.7.2)
    set(cymcp_revision e562c731a146d599e3404718ea8414bb5b96b66d)
    find_package(CyToolsCommunication ${cytools_version} EXACT CONFIG REQUIRED)
    set(sdk_components MCP Http)
    if(CYVIDEOLAB_CHAT)
        list(APPEND sdk_components ChatUI)
    endif()
    # Core resolves the transport package. Request the extra components from that
    # same installation, where ChatUI can attach to the application's CyUI targets.
    find_package(CyMCPSDK ${cymcp_version} EXACT CONFIG REQUIRED
        COMPONENTS ${sdk_components} PATHS "${CyMCPSDK_DIR}" NO_DEFAULT_PATH)

    target_sources(cyvideolab_desktop PRIVATE communication.cpp)
    target_link_libraries(cyvideolab_desktop PRIVATE CyTools::Communication)
    target_compile_definitions(cyvideolab_desktop PRIVATE
        CYVIDEOLAB_CYTOOLS_VERSION="${cytools_version}" CYVIDEOLAB_CYMCP_REVISION="${cymcp_revision}")
    if(WIN32)
        add_custom_command(TARGET cyvideolab_desktop POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:CyTools::Communication>" "$<TARGET_FILE_DIR:cyvideolab_desktop>")
    elseif(APPLE)
        set_property(TARGET cyvideolab_desktop APPEND PROPERTY INSTALL_RPATH "@loader_path/../${CMAKE_INSTALL_LIBDIR}")
    else()
        set_property(TARGET cyvideolab_desktop APPEND PROPERTY INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
    endif()
endif()
if(CYVIDEOLAB_MCP)
    target_sources(cyvideolab_desktop PRIVATE mcp_server.cpp)
endif()
if(CYVIDEOLAB_CHAT)
    target_sources(cyvideolab_desktop PRIVATE assistant_chat.cpp)
    target_link_libraries(cyvideolab_desktop PRIVATE CyMCP::ChatUI)
endif()
target_compile_definitions(cyvideolab_desktop PRIVATE CYVIDEOLAB_DESKTOP_MCP=$<BOOL:${CYVIDEOLAB_MCP}>)
target_compile_definitions(cyvideolab_desktop PRIVATE CYVIDEOLAB_DESKTOP_CHAT=$<BOOL:${CYVIDEOLAB_CHAT}>)
target_compile_definitions(cyvideolab_desktop PRIVATE CYVIDEOLAB_DESKTOP_TESTS=$<BOOL:${CYVIDEOLAB_TESTS}>)
if(CYVIDEOLAB_TESTS)
    target_include_directories(cyvideolab_desktop PRIVATE "${PROJECT_SOURCE_DIR}/ui/src")
endif()
set_target_properties(cyvideolab_desktop PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(cyvideolab_desktop PRIVATE /utf-8 /W4 /permissive-)
endif()
if(WIN32)
    set_target_properties(cyvideolab_desktop PROPERTIES WIN32_EXECUTABLE TRUE)
    get_target_property(sdl_type SDL3::SDL3 TYPE)
    if(sdl_type STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET cyvideolab_desktop POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:cyvideolab_desktop>")
        install(FILES "$<TARGET_FILE:SDL3::SDL3>" DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop)
    endif()
endif()
set(CYVIDEOLAB_WINDOWS_RUNTIME_DIRS "" CACHE STRING "Windows DLL directories for a portable desktop installation")
set(CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES "" CACHE PATH "Third-party notices for the Windows runtime DLLs")
if(WIN32 AND CYVIDEOLAB_WINDOWS_RUNTIME_DIRS)
    install(TARGETS cyvideolab_desktop RUNTIME_DEPENDENCY_SET cyvideolab_runtime
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop)
    install(RUNTIME_DEPENDENCY_SET cyvideolab_runtime
        DIRECTORIES ${CYVIDEOLAB_WINDOWS_RUNTIME_DIRS}
        PRE_EXCLUDE_REGEXES "^(api|ext)-ms-" "^(msvcp|vcruntime|concrt)140"
        POST_EXCLUDE_REGEXES [=[[/\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\]]=]
            [=[[/\\][Ss][Yy][Ss][Ww][Oo][Ww]64[/\\]]=]
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop)
else()
    install(TARGETS cyvideolab_desktop RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop)
endif()
set(notices "${CMAKE_INSTALL_DATADIR}/CyVideoLab/desktop-licenses")
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION "${notices}" RENAME CyVideoLab-MIT.txt COMPONENT Desktop)
install(FILES "${CYVIDEOLAB_CYUI_SOURCE_DIR}/LICENSE" DESTINATION "${notices}" RENAME CyUI-MIT.txt COMPONENT Desktop)
install(FILES "${backends}/LICENSE.txt" DESTINATION "${notices}" RENAME DearImGui-MIT.txt COMPONENT Desktop)
install(FILES "${CYVIDEOLAB_CYUI_SOURCE_DIR}/third_party/jetbrains-mono/OFL.txt" DESTINATION "${notices}" RENAME JetBrainsMono-OFL.txt COMPONENT Desktop)
install(FILES "${CYVIDEOLAB_CYUI_SOURCE_DIR}/examples/markdown/SDL-LICENSE.txt" DESTINATION "${notices}" RENAME SDL-zlib.txt COMPONENT Desktop)
install(FILES "${PROJECT_SOURCE_DIR}/third_party/nlohmann/LICENSE.MIT" DESTINATION "${notices}" RENAME nlohmann-MIT.txt COMPONENT Desktop)
install(FILES "${PROJECT_SOURCE_DIR}/third_party/picosha2/LICENSE" DESTINATION "${notices}" RENAME PicoSHA2-MIT.txt COMPONENT Desktop)
if(CYVIDEOLAB_MCP OR CYVIDEOLAB_CHAT)
    get_filename_component(cytools_prefix "${CyToolsCommunication_DIR}/../../.." ABSOLUTE)
    find_path(CYVIDEOLAB_CYTOOLS_LICENSE_DIR CyToolsCore-MIT.txt
        HINTS "${cytools_prefix}/share/licenses/CyToolsCommunication" NO_DEFAULT_PATH REQUIRED)
    install(IMPORTED_RUNTIME_ARTIFACTS CyTools::Communication
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Desktop
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Desktop)
    install(DIRECTORY "${CYVIDEOLAB_CYTOOLS_LICENSE_DIR}/" DESTINATION LICENCES COMPONENT Desktop
        PATTERN "SOURCES.txt" EXCLUDE)
    install(FILES "${PROJECT_SOURCE_DIR}/LICENCES/SOURCES.txt" DESTINATION LICENCES COMPONENT Desktop)
endif()
if(CYVIDEOLAB_CHAT)
    install(FILES "${CYVIDEOLAB_CYUI_SOURCE_DIR}/third_party/md4c/LICENSE.md" DESTINATION "${notices}" RENAME MD4C-MIT.txt COMPONENT Desktop)
endif()
if(WIN32 AND CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES)
    install(DIRECTORY "${CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES}/" DESTINATION "${notices}/runtime" COMPONENT Desktop)
endif()

if(CYVIDEOLAB_TESTS AND TARGET cyvideolab_validation AND CYVIDEOLAB_FFMPEG_EXECUTABLE AND CYVIDEOLAB_OPTICAL_FLOW)
    add_test(NAME cyvideolab.desktop COMMAND "${CMAKE_COMMAND}"
        "-DPlayer=$<TARGET_FILE:cyvideolab_desktop>" "-DValidator=$<TARGET_FILE:cyvideolab_validation>"
        "-DPlugin=$<TARGET_FILE:cyvideolab_source_duration>"
        "-DMedia=${PROJECT_BINARY_DIR}/tests/media" "-DOutput=${CMAKE_CURRENT_BINARY_DIR}/smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake")
    set_tests_properties(cyvideolab.desktop PROPERTIES FIXTURES_REQUIRED video_files TIMEOUT 65
        ENVIRONMENT "SDL_RENDER_DRIVER=software;SDL_VIDEO_DRIVER=dummy")
endif()

if(CYVIDEOLAB_TESTS AND CYVIDEOLAB_MCP AND CYVIDEOLAB_FFMPEG_EXECUTABLE)
    add_executable(cyvideolab_mcp_tests mcp_tests.cpp)
    target_link_libraries(cyvideolab_mcp_tests PRIVATE CyTools::Communication)
    if(MINGW)
        target_link_options(cyvideolab_mcp_tests PRIVATE -municode)
    endif()
    add_dependencies(cyvideolab_mcp_tests cyvideolab_desktop cyvideolab_source_duration)
    add_test(NAME cyvideolab.mcp COMMAND cyvideolab_mcp_tests "$<TARGET_FILE:cyvideolab_desktop>"
        "$<TARGET_FILE:cyvideolab_source_duration>" "${PROJECT_BINARY_DIR}/tests/media"
        "${CMAKE_CURRENT_BINARY_DIR}/mcp-test")
    set_tests_properties(cyvideolab.mcp PROPERTIES FIXTURES_REQUIRED video_files TIMEOUT 50)
endif()

if(CYVIDEOLAB_TESTS AND CYVIDEOLAB_CHAT AND CYVIDEOLAB_FFMPEG_EXECUTABLE)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_dependencies(cyvideolab_desktop cyvideolab_source_duration)
        add_test(NAME cyvideolab.chat COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/chat_test.py"
            "$<TARGET_FILE:cyvideolab_desktop>" "$<TARGET_FILE:cyvideolab_source_duration>"
            "${PROJECT_BINARY_DIR}/tests/media/cut.mp4" "${CMAKE_CURRENT_BINARY_DIR}/chat-smoke")
        set_tests_properties(cyvideolab.chat PROPERTIES FIXTURES_REQUIRED video_files TIMEOUT 50)
    endif()
endif()
