# frank-dk1 — Dungeon Keeper (KeeperFX) for the FRANK RP2350 boards
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The engine (keeperfx/) is KeeperFX v1.4.0, GPL-2.0 (keeperfx/LICENSE).
# The board code is frank-sdk's (the frank-sdk submodule).
#
# ./build.sh BOARD   (BOARD: M2 NA NB OL FN FZ Z0; FRANK_SDK may point at another frank-sdk)
cmake_minimum_required(VERSION 3.19)

set(DK_BOARDS M2 NA NB OL FN FZ Z0)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${DK_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(NOT FRANK_BOARD IN_LIST DK_BOARDS)
    message(FATAL_ERROR "frank-dk1: FRANK_BOARD must be one of ${DK_BOARDS}")
endif()
if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
# FRANK Next: SPI on the SDIO pins (no SDIO driver: its SRAM is the game's)
if(FRANK_BOARD MATCHES "^(NA|NB)$")
    set(FRANK_SD_SPI_ONLY ON CACHE BOOL "An SDIO board's microSD over SPI only" FORCE)
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(${FRANK_SDK}/cmake/board.cmake)

include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(frank_dk1 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
pico_sdk_init()

add_subdirectory(${FRANK_SDK_DIR} frank-sdk)

file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/version.txt ${CMAKE_CURRENT_LIST_DIR}/tools/engine_sources.py)

# ---- the engine: KeeperFX, its sources as tools/engine_sources.py lists them ----
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/engine_sources.py
    OUTPUT_VARIABLE _kfx_lists OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" "|" _kfx_lists "${_kfx_lists}")
string(REGEX REPLACE "\\|.*$" "" KFX_SOURCES "${_kfx_lists}")
string(REGEX REPLACE "^[^|]*\\|" "" KFX_CXX_EXCEPTIONS "${_kfx_lists}")
list(TRANSFORM KFX_SOURCES PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
list(TRANSFORM KFX_CXX_EXCEPTIONS PREPEND "${CMAKE_CURRENT_LIST_DIR}/")

set(KFX_INCLUDES
    ${CMAKE_CURRENT_LIST_DIR}/src/compat
    ${CMAKE_CURRENT_LIST_DIR}/src/port
    ${CMAKE_CURRENT_LIST_DIR}/keeperfx/src
    ${CMAKE_CURRENT_LIST_DIR}/keeperfx/deps/centitoml
    ${CMAKE_CURRENT_LIST_DIR}/third_party/centijson
    ${CMAKE_CURRENT_LIST_DIR}/third_party/miniz)
set(KFX_DEFINES FRANK_DK1=1 BFDEBUG_LEVEL=0 SPNG_STATIC=1
    MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ARCHIVE_WRITING_APIS)
# x86's signed char, and enums of int size: the engine reads its structs
# straight from the game's files (frank-sdk: frank_no_short_enums)
set(KFX_FLAGS -fsigned-char -fno-short-enums -O2 -w
    -include ${CMAKE_CURRENT_LIST_DIR}/src/compat/kfx_board.h)

add_library(kfx_engine OBJECT ${KFX_SOURCES})
target_include_directories(kfx_engine PRIVATE ${KFX_INCLUDES})
target_compile_definitions(kfx_engine PRIVATE ${KFX_DEFINES})
target_compile_options(kfx_engine PRIVATE ${KFX_FLAGS}
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
# the TOML/JSON reader's memory apart from the game's (src/port/kfx_dom_alloc.c)
set_source_files_properties(
    ${CMAKE_CURRENT_LIST_DIR}/third_party/centijson/json.c
    ${CMAKE_CURRENT_LIST_DIR}/third_party/centijson/json-dom.c
    ${CMAKE_CURRENT_LIST_DIR}/third_party/centijson/value.c
    ${CMAKE_CURRENT_LIST_DIR}/keeperfx/deps/centitoml/toml_api.c
    TARGET_DIRECTORY kfx_engine
    PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/src/compat/kfx_dom_alloc.h")
# the SDK builds C++ with -fno-exceptions; these files catch the library's
set_source_files_properties(${KFX_CXX_EXCEPTIONS} TARGET_DIRECTORY kfx_engine
    PROPERTIES COMPILE_OPTIONS "-fexceptions;-funwind-tables")
# no SDK in the engine (src/port is its side of the board): an OBJECT
# library linked with SDK targets would take their sources in, into PSRAM

# ---- the firmware: the board's side of the engine (src/port) ----
add_executable(frank_dk1
    src/port/kfx_main.c
    src/port/kfx_put.c
    src/port/kfx_progress.c
    src/port/kfx_cfg.c
    src/port/kfx_game.c
    src/port/kfx_ui.c
    src/port/kfx_ui_hal.c
    src/ui/dklogo.c
    src/ui/fonts.c
    src/ui/gfx.c
    src/ui/ingame.c
    src/ui/page.c
    src/ui/palette.c
    src/ui/settings_ui.c
    src/ui/theme.c
    src/ui/ui_core.c
    src/ui/welcome.c
    src/port/kfx_movie.cpp
    src/port/fsdl2.c
    src/port/kfx_video.c
    src/port/kfx_gpoly.c
    src/port/kfx_flash.c
    src/port/kfx_unaligned.c
    src/port/kfx_toml.c
    src/port/kfx_heapwatch.c
    src/port/kfx_dom_alloc.c
    src/port/kfx_sprcache.c
    src/port/kfx_watch.c
    src/port/kfx_sndconv.c
    src/port/kfx_harness.c
    src/port/kfx_fs.c
    src/port/kfx_dircache.c
    src/port/kfx_sound.c
    src/port/kfx_stubs.c
    src/port/kfx_lua_stub.c
    $<TARGET_OBJECTS:kfx_engine>
)
target_include_directories(frank_dk1 PRIVATE src src/port src/ui ${KFX_INCLUDES})
target_compile_definitions(frank_dk1 PRIVATE FW_NAME="frank-dk1" FW_VERSION="${FW_VERSION}"
    DK_BOARD="${FRANK_BOARD}" ${KFX_DEFINES})
target_compile_options(frank_dk1 PRIVATE -fsigned-char -fno-short-enums)
target_link_libraries(frank_dk1 frank_video frank_audio frank_storage frank_input
    pico_multicore hardware_dma hardware_flash hardware_xip_cache)
# the flash mirror of the game's files (src/port/kfx_flash.c): above the
# firmware, below frank-kickstart's sectors (0xFBF000 on)
set(KFX_FLASH_OFFSET 0x400000)
# The image starts at the safe clocks, 378 / 66 / 66 MHz (CPU / PSRAM /
# flash); the settings' ones (504 and the board's own top memory speeds) are
# put to work at the start (src/port/kfx_cfg.c)
target_compile_definitions(frank_dk1 PRIVATE FRANK_CPU_MHZ=378 FRANK_VREG=VREG_VOLTAGE_1_50
    FRANK_PSRAM_MHZ=66 FRANK_FLASH_MHZ=66)
target_link_options(frank_dk1 PRIVATE -Wl,--wrap=frank_reboot_clean)
if(FRANK_HDMI_BACKEND STREQUAL "pio")
    # Z0: the HDMI comes from the PIO, whose tables are in both scratch banks
    # and whose 640x480 mode takes 27 KB more: a sheet of textures less for it
    target_compile_definitions(frank_dk1 PRIVATE KV_PIO=1 OWN_SHEETS=1 FRANK_CORE1_STACK=2560)
else()
    # core 1's stack in the scratch bank nothing else uses
    target_compile_definitions(frank_dk1 PRIVATE FRANK_CORE1_STACK=4096
        FRANK_CORE1_STACK_SECTION=".scratch_y.core1_stack")
endif()
target_compile_definitions(frank_dk1 PRIVATE KFX_FLASH_OFFSET=${KFX_FLASH_OFFSET}u)
target_link_options(frank_dk1 PRIVATE -Wl,--defsym=__kfx_flash_offset=${KFX_FLASH_OFFSET})
frank_firmware(frank_dk1 NAME frank-dk1)
# a failed malloc returns NULL (the engine checks), not a panic
target_compile_definitions(frank_dk1 PRIVATE PICO_MALLOC_PANIC=0)
# the films' decoder (third_party/libsmackerdec, LGPL-2.1+), its own SDL.h:
# a file interface on the C library's (src/port/kfx_movie.cpp plays the films)
set(SMK_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/libsmackerdec)
set(SMK_SRC ${SMK_DIR}/src/BitReader.cpp ${SMK_DIR}/src/FileStream.cpp ${SMK_DIR}/src/LogError.cpp
    ${SMK_DIR}/src/SmackerDecoder.cpp)
target_sources(frank_dk1 PRIVATE ${SMK_SRC})
set_source_files_properties(${SMK_SRC} src/port/kfx_movie.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${SMK_DIR}/shim;${SMK_DIR}/include"
    COMPILE_OPTIONS "-fexceptions")  # a film too big for the heap is skipped, not a crash
# the console's USB receive buffer: the SDK's 64 bytes take a packet a
# millisecond; tools/put.py sends files through it (src/port/kfx_put.c)
target_compile_definitions(frank_dk1 PRIVATE CFG_TUD_CDC_RX_BUFSIZE=1024 CFG_TUD_CDC_EP_BUFSIZE=512)
# the heap watched (src/port/kfx_heapwatch.c)
target_link_options(frank_dk1 PRIVATE -Wl,--wrap=_malloc_r -Wl,--wrap=_calloc_r -Wl,--wrap=_realloc_r -Wl,--wrap=_free_r)
target_link_options(frank_dk1 PRIVATE -Wl,--wrap=disk_read -Wl,--wrap=disk_write -Wl,--wrap=disk_initialize)
target_link_options(frank_dk1 PRIVATE -Wl,--no-enum-size-warning)

# The engine's .data and .bss in PSRAM (its game state is megabytes); what is
# hot moves back to SRAM by section (.time_critical, .sram_bss).
file(READ ${FRANK_SDK_DIR}/ld/memmap_frank.ld _ld)
set(_from "        __psram_data_start__ = .;\n        *(.psram_data*)")
set(_to "        __psram_data_start__ = .;\n        *kfx_engine.dir/*.o(.data .data.* .sdata .sdata.*)\n        *(.psram_data*)")
string(FIND "${_ld}" "${_from}" _at)
if(_at LESS 0)
    message(FATAL_ERROR "frank-dk1: memmap_frank.ld's .psram_data changed")
endif()
string(REPLACE "${_from}" "${_to}" _ld "${_ld}")
set(_from "        __psram_bss_start__ = .;\n        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.psram_bss*)))")
set(_to "        __psram_bss_start__ = .;\n        *kfx_engine.dir/*.o(.bss .bss.* .sbss .sbss.* COMMON)\n        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.psram_bss*)))")
string(FIND "${_ld}" "${_from}" _at)
if(_at LESS 0)
    message(FATAL_ERROR "frank-dk1: memmap_frank.ld's .psram_bss changed")
endif()
string(REPLACE "${_from}" "${_to}" _ld "${_ld}")
string(APPEND _ld "
/* frank-dk1: the flash mirror of the game's files starts above the firmware */
ASSERT(__flash_binary_end <= 0x10000000 + __kfx_flash_offset, \"the firmware reaches the flash mirror (KFX_FLASH_OFFSET)\")
")
# The rasterisers and the view's renderer run from SRAM, out of the XIP
# cache the flash and the PSRAM share (their .text goes with .data's)
set(KFX_SRAM_CODE bflib_render_trig bflib_render_gpoly bflib_vidraw bflib_vidraw_spr_norm
    bflib_vidraw_spr_onec bflib_vidraw_spr_remp engine_render)
set(_ex "")
foreach(_f ${KFX_SRAM_CODE})
    string(APPEND _ex " *${_f}.c.o")
endforeach()
set(_from "*libm.a:) .text*)")
string(FIND "${_ld}" "${_from}" _at)
if(_at LESS 0)
    message(FATAL_ERROR "frank-dk1: memmap_frank.ld's .text exclusions changed")
endif()
string(SUBSTRING "${_ld}" 0 ${_at} _head)
string(SUBSTRING "${_ld}" ${_at} -1 _tail)
string(REPLACE "${_from}" "*libm.a:${_ex}) .text*)" _tail "${_tail}")
set(_ld "${_head}${_tail}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/memmap_dk1.ld "${_ld}")
pico_set_linker_script(frank_dk1 ${CMAKE_CURRENT_BINARY_DIR}/memmap_dk1.ld)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FRANK_SDK_DIR}/ld/memmap_frank.ld)
