file(MAKE_DIRECTORY "${Output}")
file(REMOVE "${Output}/timeline.bmp" "${Output}/plugin-timeline.bmp" "${Output}/mismatch.bmp")
set(video "${Media}/object_removed.mkv")
set(report "${Output}/report.json")
execute_process(COMMAND "${Validator}" report "${video}" "${report}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${Player}" "${video}" --report "${report}" --exercise-timeline --capture "${Output}/timeline.bmp"
    COMMAND_ERROR_IS_FATAL ANY)
if(NOT EXISTS "${Output}/timeline.bmp")
    message(FATAL_ERROR "The desktop player did not render the selected marker")
endif()

set(plugin_video "${Media}/cut.mp4")
set(plugin_report "${Output}/plugin-report.json")
execute_process(COMMAND "${Validator}" report "${plugin_video}" "${plugin_report}"
    --plugin "${Plugin}" --plugins-only COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${Player}" "${plugin_video}" --report "${plugin_report}" --at 1
    --all-observations --exercise-tool org.cyvideolab.source_duration --capture "${Output}/plugin-timeline.bmp"
    COMMAND_ERROR_IS_FATAL ANY)
if(NOT EXISTS "${Output}/plugin-timeline.bmp")
    message(FATAL_ERROR "The desktop player did not render the selected plugin marker")
endif()
execute_process(COMMAND "${Player}" "${Media}/object_present.mkv" --report "${report}" --capture "${Output}/mismatch.bmp"
    RESULT_VARIABLE mismatch)
if(NOT "${mismatch}" STREQUAL "1" OR NOT EXISTS "${Output}/mismatch.bmp")
    message(FATAL_ERROR "The desktop player did not reject a report from another video")
endif()
