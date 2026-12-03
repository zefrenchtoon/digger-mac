# Digger for Macintosh 68k
# Helpers to build standalone resource files and a multi-file HFS disk image
# with the tools shipped by the Retro68 toolchain (Rez, hfsutils).

include_guard(GLOBAL)

if(NOT REZ)
    message(FATAL_ERROR "REZ is not defined: configure with the Retro68 toolchain file")
endif()

get_filename_component(_digger_toolchain_bin "${REZ}" DIRECTORY)
find_program(HFORMAT_EXECUTABLE hformat HINTS "${_digger_toolchain_bin}")
find_program(HMOUNT_EXECUTABLE hmount HINTS "${_digger_toolchain_bin}")
find_program(HCOPY_EXECUTABLE hcopy HINTS "${_digger_toolchain_bin}")
find_program(HUMOUNT_EXECUTABLE humount HINTS "${_digger_toolchain_bin}")

set(_digger_make_disk_script "${CMAKE_CURRENT_LIST_DIR}/MakeDiskImage.cmake")

# digger_add_resource_file(<target>
#     OUTPUT <file.bin>      MacBinary output, relative to the binary dir
#     TYPE <4cc> CREATOR <4cc>
#     SOURCES <file.r>...)
#
# Compiles the given Rez sources into a single resource-only file.
function(digger_add_resource_file target)
    cmake_parse_arguments(ARG "" "OUTPUT;TYPE;CREATOR" "SOURCES" ${ARGN})

    set(output "${CMAKE_CURRENT_BINARY_DIR}/${ARG_OUTPUT}")
    set(sources)
    foreach(src ${ARG_SOURCES})
        get_filename_component(abs "${src}" ABSOLUTE)
        list(APPEND sources "${abs}")
    endforeach()

    set(include_options ${REZ_INCLUDE_PATH} "${PROJECT_SOURCE_DIR}/res")
    list(TRANSFORM include_options PREPEND -I)

    add_custom_command(
        OUTPUT "${output}"
        COMMAND ${REZ} ${sources} ${include_options}
                -t "${ARG_TYPE}" -c "${ARG_CREATOR}" -o "${output}"
        DEPENDS ${sources}
        COMMENT "Rez ${ARG_OUTPUT}"
        VERBATIM)

    add_custom_target(${target} ALL DEPENDS "${output}")
    set_target_properties(${target} PROPERTIES DIGGER_OUTPUT "${output}")
endfunction()

# digger_add_disk_image(<target>
#     OUTPUT <file.dsk> VOLUME <name> SIZE_KB <n>
#     FILES <file.bin> <Mac file name> [<file.bin> <Mac file name>]...
#     DEPENDS <targets>...)
#
# Creates an HFS disk image holding every MacBinary file under its Finder name.
function(digger_add_disk_image target)
    cmake_parse_arguments(ARG "" "OUTPUT;VOLUME;SIZE_KB" "FILES;DEPENDS" ${ARGN})

    if(NOT HFORMAT_EXECUTABLE OR NOT HMOUNT_EXECUTABLE
       OR NOT HCOPY_EXECUTABLE OR NOT HUMOUNT_EXECUTABLE)
        message(WARNING "hfsutils not found: disk image ${ARG_OUTPUT} will not be built")
        return()
    endif()

    set(output "${CMAKE_CURRENT_BINARY_DIR}/${ARG_OUTPUT}")
    set(bin_files)
    list(LENGTH ARG_FILES count)
    math(EXPR last "${count} - 1")
    foreach(i RANGE 0 ${last} 2)
        list(GET ARG_FILES ${i} bin)
        list(APPEND bin_files "${bin}")
    endforeach()

    string(REPLACE ";" "|" files_arg "${ARG_FILES}")

    add_custom_command(
        OUTPUT "${output}"
        COMMAND ${CMAKE_COMMAND}
                "-DOUTPUT=${output}"
                "-DVOLUME=${ARG_VOLUME}"
                "-DSIZE_KB=${ARG_SIZE_KB}"
                "-DFILES=${files_arg}"
                "-DHFORMAT=${HFORMAT_EXECUTABLE}"
                "-DHMOUNT=${HMOUNT_EXECUTABLE}"
                "-DHCOPY=${HCOPY_EXECUTABLE}"
                "-DHUMOUNT=${HUMOUNT_EXECUTABLE}"
                -P "${_digger_make_disk_script}"
        DEPENDS ${bin_files} ${ARG_DEPENDS} "${_digger_make_disk_script}"
        COMMENT "Building disk image ${ARG_OUTPUT}"
        VERBATIM)

    add_custom_target(${target} ALL DEPENDS "${output}")
    if(ARG_DEPENDS)
        add_dependencies(${target} ${ARG_DEPENDS})
    endif()
endfunction()
