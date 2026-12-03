# Digger for Macintosh 68k
# Script mode helper: creates an HFS disk image and copies MacBinary files.
#
# Variables: OUTPUT, VOLUME, SIZE_KB, FILES ("bin|Mac name|bin|Mac name..."),
#            HFORMAT, HMOUNT, HCOPY, HUMOUNT.

string(REPLACE "|" ";" files "${FILES}")

file(REMOVE "${OUTPUT}")

# hfsutils needs an existing file of the final size.
math(EXPR size_bytes "${SIZE_KB} * 1024")
execute_process(
    COMMAND truncate -s ${size_bytes} "${OUTPUT}"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Unable to allocate ${OUTPUT}")
endif()

function(run_checked)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE rc OUTPUT_QUIET)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "Command failed (${rc}): ${ARGN}")
    endif()
endfunction()

run_checked("${HFORMAT}" -l "${VOLUME}" "${OUTPUT}")
run_checked("${HMOUNT}" "${OUTPUT}")

list(LENGTH files count)
math(EXPR last "${count} - 1")
foreach(i RANGE 0 ${last} 2)
    math(EXPR j "${i} + 1")
    list(GET files ${i} bin)
    list(GET files ${j} mac_name)
    run_checked("${HCOPY}" -m "${bin}" ":${mac_name}")
endforeach()

run_checked("${HUMOUNT}")
