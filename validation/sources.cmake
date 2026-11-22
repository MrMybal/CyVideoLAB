include("${CMAKE_CURRENT_LIST_DIR}/reference-hashes.cmake")
file(MAKE_DIRECTORY "${Output}")

function(fetch url name digest)
    set(file "${Output}/${name}")
    if(EXISTS "${file}")
        file(SHA256 "${file}" current)
        if(current STREQUAL digest)
            return()
        endif()
        message(FATAL_ERROR "The existing source differs from its pinned SHA-256: ${file}")
    endif()
    file(DOWNLOAD "${url}" "${file}.partial" TLS_VERIFY ON EXPECTED_HASH SHA256=${digest} STATUS result
        TIMEOUT 180 INACTIVITY_TIMEOUT 30)
    list(GET result 0 code)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "Downloading ${name} failed: ${result}")
    endif()
    file(RENAME "${file}.partial" "${file}")
endfunction()

fetch("https://raw.githubusercontent.com/scikit-image/scikit-image/v0.24.0/skimage/data/astronaut.png"
    "${astronaut_file}" "${astronaut_sha}")
fetch("https://images-assets.nasa.gov/image/S69-31741/S69-31741~small.jpg"
    "${armstrong_file}" "${armstrong_sha}")
fetch("https://obamawhitehouse.archives.gov/videos/2016/July/20160716_Weekly_Address_HD.mp4"
    "${speech_file}" "${speech_sha}")
