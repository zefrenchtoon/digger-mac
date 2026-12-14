cmake_minimum_required(VERSION 3.15)

project(DiggerMac
    VERSION 0.1.0
    DESCRIPTION "Digger for Macintosh 68k (Mac SE / Mac IIsi)"
    LANGUAGES C)

if(NOT CMAKE_SYSTEM_NAME MATCHES Retro68)
    message(FATAL_ERROR
        "Configure with the Retro68 68k toolchain, e.g. "
        "-DCMAKE_TOOLCHAIN_FILE=<Retro68>/m68k-apple-macos/cmake/retro68.toolchain.cmake "
        "(see build.sh / build.ps1)")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(DiggerResources)

set(DIGGER_CREATOR "DIGR")
set(DIGGER_DISK_SIZE_KB 1440 CACHE STRING "Size of the distribution disk image in KiB")
option(DIGGER_AUDIO_DIAGNOSTICS "Build the instrumented audio diagnostic disk" OFF)

# ---------------------------------------------------------------------------
# Generated asset resources
# ---------------------------------------------------------------------------

find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(_digger_spec_dir "${PROJECT_SOURCE_DIR}/spec/digsrc")
set(_digger_sprite_sources
    "${_digger_spec_dir}/mkg.c"
    "${_digger_spec_dir}/cga.spr"
    "${_digger_spec_dir}/vga.spr"
    "${_digger_spec_dir}/cgatext.spr"
    "${_digger_spec_dir}/vgatext.spr"
    "${_digger_spec_dir}/ctitle.bmp"
    "${_digger_spec_dir}/vtitle.bmp"
)
set(_digger_asset_sources ${_digger_sprite_sources}
    "${_digger_spec_dir}/sound.c")
set(_digger_can_generate_assets ${Python3_Interpreter_FOUND})
if(_digger_can_generate_assets)
    foreach(_source IN LISTS _digger_asset_sources)
        if(NOT EXISTS "${_source}")
            set(_digger_can_generate_assets OFF)
            break()
        endif()
    endforeach()
endif()

if(_digger_can_generate_assets)
    set(_sprite_resource_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(_digger_graphics_bw_r "${_sprite_resource_dir}/graphics_bw_sprites.r")
    set(_digger_graphics_color_r "${_sprite_resource_dir}/graphics_color_sprites.r")

    add_custom_command(
        OUTPUT "${_digger_graphics_bw_r}" "${_digger_graphics_color_r}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_sprite_resource_dir}"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/spr2rez.py"
                --spec "${_digger_spec_dir}"
                --bw-output "${_digger_graphics_bw_r}"
                --color-output "${_digger_graphics_color_r}"
                --preview-dir "${CMAKE_CURRENT_BINARY_DIR}/sprite-previews"
        DEPENDS
            "${PROJECT_SOURCE_DIR}/tools/spr2rez.py"
            ${_digger_sprite_sources}
        COMMENT "Generating Digger sprite resources"
        VERBATIM)

    set(_digger_sounds_r "${_sprite_resource_dir}/sounds.r")
    add_custom_command(
        OUTPUT "${_digger_sounds_r}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_sprite_resource_dir}"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/snd2rez.py"
                --source "${_digger_spec_dir}/sound.c"
                --output "${_digger_sounds_r}"
        DEPENDS
            "${PROJECT_SOURCE_DIR}/tools/snd2rez.py"
            "${_digger_spec_dir}/sound.c"
        COMMENT "Generating Digger sound resources"
        VERBATIM)
else()
    set(_digger_graphics_bw_r
        "${PROJECT_SOURCE_DIR}/res/generated/graphics_bw_sprites.r")
    set(_digger_graphics_color_r
        "${PROJECT_SOURCE_DIR}/res/generated/graphics_color_sprites.r")
    set(_digger_sounds_r "${PROJECT_SOURCE_DIR}/res/generated/sounds.r")
    if(Python3_Interpreter_FOUND)
        message(STATUS
            "Reference sources not found; using committed generated resources")
    else()
        message(STATUS "Python 3 not found; using committed generated resources")
    endif()
endif()

if(Python3_Interpreter_FOUND AND EXISTS "${_digger_spec_dir}/main.c")
    set(_digger_levels_r "${CMAKE_CURRENT_BINARY_DIR}/generated/levels.r")
    add_custom_command(
        OUTPUT "${_digger_levels_r}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_CURRENT_BINARY_DIR}/generated"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/lev2rez.py"
                --source "${_digger_spec_dir}/main.c"
                --output "${_digger_levels_r}"
        DEPENDS
            "${PROJECT_SOURCE_DIR}/tools/lev2rez.py"
            "${_digger_spec_dir}/main.c"
        COMMENT "Generating Digger level resources"
        VERBATIM)
else()
    set(_digger_levels_r "${PROJECT_SOURCE_DIR}/res/generated/levels.r")
    if(Python3_Interpreter_FOUND)
        message(STATUS
            "Level source not found; using committed generated resources")
    endif()
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

set(DIGGER_SOURCES
    src/main.c
    src/platform/mac/mac_env.c
    src/platform/mac/mac_game.c
    src/platform/mac/mac_input.c
    src/platform/mac/mac_level_renderer.c
    src/platform/mac/mac_levels.c
    src/platform/mac/mac_timing.c
    src/platform/mac/mac_video.c
    src/platform/mac/mac_sound.c
    src/platform/mac/mac_resfiles.c
    src/platform/mac/sound_test.c
    src/platform/mac/mac_sprites.c
    src/platform/mac/sprite_viewer.c
)

add_application(Digger
    ${DIGGER_SOURCES}
    res/app/digger.r
    res/generated/finder_icons.r
    CREATOR "${DIGGER_CREATOR}"
)

target_include_directories(Digger PRIVATE src)
target_compile_options(Digger PRIVATE -Wall -Wno-pointer-sign -Os -ffunction-sections)
set_target_properties(Digger PROPERTIES LINK_FLAGS "-Wl,-gc-sections")

add_custom_target(DiggerFinderBundleFlag
    COMMAND ${Python3_EXECUTABLE}
            "${PROJECT_SOURCE_DIR}/tools/set_bundle_flag.py"
            --file "${CMAKE_CURRENT_BINARY_DIR}/Digger.bin"
    DEPENDS "${PROJECT_SOURCE_DIR}/tools/set_bundle_flag.py"
    COMMENT "Setting Digger's Finder bundle flag"
    VERBATIM)
add_dependencies(DiggerFinderBundleFlag Digger_APPL)

if(DIGGER_AUDIO_DIAGNOSTICS)
    target_compile_definitions(Digger PRIVATE DIGGER_AUDIO_DIAGNOSTICS)
    set(digger_disk_name "DiggerMac-AudioDiag.dsk")
    set(digger_volume_name "Digger Audio Diag")
else()
    set(digger_disk_name "DiggerMac.dsk")
    set(digger_volume_name "Digger")
endif()

# ---------------------------------------------------------------------------
# External resource files
# ---------------------------------------------------------------------------

digger_add_resource_file(DiggerSounds
    OUTPUT "Digger Sounds.bin" TYPE DSND CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/sounds.r "${_digger_sounds_r}")

digger_add_resource_file(DiggerGraphicsBW
    OUTPUT "Digger BW Graphics.bin" TYPE DGBW CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/graphics_bw.r "${_digger_graphics_bw_r}")

digger_add_resource_file(DiggerGraphicsColor
    OUTPUT "Digger Color Graphics.bin" TYPE DGCL CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/graphics_color.r "${_digger_graphics_color_r}")

digger_add_resource_file(DiggerLevels
    OUTPUT "Digger Levels.bin" TYPE DLVL CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/levels.r "${_digger_levels_r}")

# ---------------------------------------------------------------------------
# Distribution disk image: application + resource files
# ---------------------------------------------------------------------------

digger_add_disk_image(DiggerDisk
    OUTPUT "${digger_disk_name}"
    VOLUME "${digger_volume_name}"
    SIZE_KB ${DIGGER_DISK_SIZE_KB}
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/Digger.bin"                "Digger"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Sounds.bin"         "Digger Sounds"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger BW Graphics.bin"    "Digger B&W Graphics"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Color Graphics.bin" "Digger Color Graphics"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Levels.bin"         "Digger Levels"
    DEPENDS Digger_APPL DiggerFinderBundleFlag
        DiggerSounds DiggerGraphicsBW DiggerGraphicsColor DiggerLevels
)
