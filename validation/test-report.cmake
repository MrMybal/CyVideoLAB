file(MAKE_DIRECTORY "${Output}")
execute_process(COMMAND "${Validator}" report "${Media}/object_removed.mkv" "${Output}/all.json"
    COMMAND_ERROR_IS_FATAL ANY)
file(READ "${Output}/all.json" report)
string(JSON version GET "${report}" schema_version)
string(JSON count LENGTH "${report}" detectors)
string(JSON digest GET "${report}" source sha256)
file(SHA256 "${Media}/object_removed.mkv" expected_digest)
if(NOT version EQUAL 1 OR NOT count EQUAL 4 OR NOT digest STREQUAL expected_digest)
    message(FATAL_ERROR "Report schema, detector count or source SHA-256 is incorrect")
endif()
execute_process(COMMAND "${Validator}" report "${Media}/object_removed.mkv" "${Media}/object_removed.mkv"
    RESULT_VARIABLE overwrite_result OUTPUT_QUIET ERROR_QUIET)
file(SHA256 "${Media}/object_removed.mkv" digest_after_attempt)
if(overwrite_result EQUAL 0 OR NOT digest_after_attempt STREQUAL expected_digest)
    message(FATAL_ERROR "Report command accepted an output path that overwrites the analyzed video")
endif()
string(JSON face_status GET "${report}" detectors 0 status)
string(JSON lip_status GET "${report}" detectors 1 status)
string(JSON compression_status GET "${report}" detectors 3 status)
if(NOT face_status STREQUAL "unavailable" OR NOT lip_status STREQUAL "unavailable"
   OR NOT compression_status STREQUAL "unavailable")
    message(FATAL_ERROR "Unavailable detectors must remain explicit in a common report")
endif()
string(JSON object_status GET "${report}" detectors 2 status)
if(OpticalFlow)
    string(JSON frame GET "${report}" detectors 2 observations 0 start frame)
    string(JSON reference_frame GET "${report}" detectors 2 observations 0 region frame)
    string(JSON pts TYPE "${report}" detectors 2 observations 0 start pts)
    if(NOT object_status STREQUAL "completed" OR NOT frame EQUAL 10
       OR NOT reference_frame EQUAL 9 OR NOT pts STREQUAL "OBJECT")
        message(FATAL_ERROR "Incorrect localization or timestamps in the object-removal report")
    endif()
elseif(NOT object_status STREQUAL "unavailable")
    message(FATAL_ERROR "Disabled object-removal detector should be unavailable")
endif()

file(COPY_FILE "${Media}/object_removed.mkv" "${Output}/object_removed.mkv" ONLY_IF_DIFFERENT)
file(COPY_FILE "${Media}/object_present.mkv" "${Output}/object_present.mkv" ONLY_IF_DIFFERENT)
file(WRITE "${Output}/manifest.json" [=[
{"schema_version":1,"cases":[
  {"id":"positive","source_group":"fixture","file":"object_removed.mkv","detector":"object_removal","label":"positive","expected":{"onset_seconds":0.4}},
  {"id":"negative","source_group":"fixture","file":"object_present.mkv","detector":"object_removal","label":"negative"},
  {"id":"missing","source_group":"fixture","file":"missing.mkv","detector":"object_removal","label":"negative"}
]}
]=])
execute_process(COMMAND "${Validator}" corpus "${Output}/manifest.json" "${Output}/corpus"
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
file(READ "${Output}/corpus/summary.json" summary)
string(JSON missing GET "${summary}" detectors object_removal missing_media)
if(NOT missing EQUAL 1)
    message(FATAL_ERROR "Missing assets must remain outside the confusion matrix")
endif()
if(OpticalFlow)
    foreach(metric IN ITEMS true_positive true_negative annotation_matches)
        string(JSON value GET "${summary}" detectors object_removal ${metric})
        if(NOT value EQUAL 1)
            message(FATAL_ERROR "Incorrect corpus metric: ${metric}")
        endif()
    endforeach()
endif()
