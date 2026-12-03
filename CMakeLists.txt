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

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

set(DIGGER_SOURCES
    src/main.c
    src/platform/mac/mac_env.c
    src/platform/mac/mac_resfiles.c
)

add_application(Digger
    ${DIGGER_SOURCES}
    res/app/digger.r
    CREATOR "${DIGGER_CREATOR}"
)

target_include_directories(Digger PRIVATE src)
target_compile_options(Digger PRIVATE -Wall -Wno-pointer-sign -Os -ffunction-sections)
set_target_properties(Digger PROPERTIES LINK_FLAGS "-Wl,-gc-sections")

# ---------------------------------------------------------------------------
# External resource files
# ---------------------------------------------------------------------------

digger_add_resource_file(DiggerSounds
    OUTPUT "Digger Sounds.bin" TYPE DSND CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/sounds.r)

digger_add_resource_file(DiggerGraphicsBW
    OUTPUT "Digger BW Graphics.bin" TYPE DGBW CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/graphics_bw.r)

digger_add_resource_file(DiggerGraphicsColor
    OUTPUT "Digger Color Graphics.bin" TYPE DGCL CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/graphics_color.r)

digger_add_resource_file(DiggerLevels
    OUTPUT "Digger Levels.bin" TYPE DLVL CREATOR "${DIGGER_CREATOR}"
    SOURCES res/files/levels.r)

# ---------------------------------------------------------------------------
# Distribution disk image: application + resource files
# ---------------------------------------------------------------------------

digger_add_disk_image(DiggerDisk
    OUTPUT "DiggerMac.dsk"
    VOLUME "Digger"
    SIZE_KB ${DIGGER_DISK_SIZE_KB}
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/Digger.bin"                "Digger"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Sounds.bin"         "Digger Sounds"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger BW Graphics.bin"    "Digger B&W Graphics"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Color Graphics.bin" "Digger Color Graphics"
        "${CMAKE_CURRENT_BINARY_DIR}/Digger Levels.bin"         "Digger Levels"
    DEPENDS Digger_APPL DiggerSounds DiggerGraphicsBW DiggerGraphicsColor DiggerLevels
)
