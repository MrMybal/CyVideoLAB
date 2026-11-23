file(MAKE_DIRECTORY "${Output}")
file(REMOVE "${Output}/timeline.bmp" "${Output}/plugin-timeline.bmp" "${Output}/mismatch.bmp" "${Output}/case.bmp"
    "${Output}/expert-report.html")
file(REMOVE_RECURSE "${Output}/profile")
set(video "${Media}/object_removed.mkv")
set(report "${Output}/report.json")
execute_process(COMMAND "${Validator}" report "${video}" "${report}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${Player}" --no-plugin-folder --profile "${Output}/profile" "${video}" --report "${report}" --exercise-timeline --capture "${Output}/timeline.bmp"
    COMMAND_ERROR_IS_FATAL ANY)
if(NOT EXISTS "${Output}/timeline.bmp")
    message(FATAL_ERROR "The desktop player did not render the selected marker")
endif()

set(plugin_video "${Media}/cut.mp4")
set(plugin_report "${Output}/plugin-report.json")
execute_process(COMMAND "${Validator}" report "${plugin_video}" "${plugin_report}"
    --plugin "${Plugin}" --plugins-only COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${Player}" --no-plugin-folder --profile "${Output}/profile" "${plugin_video}" --report "${plugin_report}" --at 1
    --all-observations --exercise-tool org.cyvideolab.source_duration --capture "${Output}/plugin-timeline.bmp"
    COMMAND_ERROR_IS_FATAL ANY)
if(NOT EXISTS "${Output}/plugin-timeline.bmp")
    message(FATAL_ERROR "The desktop player did not render the selected plugin marker")
endif()
execute_process(COMMAND "${Player}" --no-plugin-folder --profile "${Output}/profile" "${Media}/object_present.mkv" --report "${report}" --capture "${Output}/mismatch.bmp"
    RESULT_VARIABLE mismatch)
if(NOT "${mismatch}" STREQUAL "1" OR NOT EXISTS "${Output}/mismatch.bmp")
    message(FATAL_ERROR "The desktop player did not reject a report from another video")
endif()

# Case file: a bookmark with its snapshot, the journal and the expert report, in an isolated profile.
execute_process(COMMAND "${Player}" --no-plugin-folder --profile "${Output}/profile" "${video}" --report "${report}"
    --exercise-case "${Output}/expert-report.html" --capture "${Output}/case.bmp" COMMAND_ERROR_IS_FATAL ANY)
file(READ "${Output}/expert-report.html" expert)
file(SHA256 "${video}" video_sha)
foreach(expected "${video_sha}" "TEST-001" "Exercise observation" "data:image/png;base64,")
    string(FIND "${expert}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "The expert report lacks ${expected}")
    endif()
endforeach()
file(GLOB snapshots "${Output}/profile/cases/${video_sha}/bookmark-*.png")
if(NOT snapshots)
    message(FATAL_ERROR "The bookmark snapshot was not saved in the case folder")
endif()
