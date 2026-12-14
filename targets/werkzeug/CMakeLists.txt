cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(werkzeug C CXX ASM)

add_executable(werkzeug
        ${CMAKE_CURRENT_LIST_DIR}/werkzeug.c
        ${CMAKE_CURRENT_LIST_DIR}/usb.c
        ${CMAKE_CURRENT_LIST_DIR}/../../basic.c
        ${CMAKE_CURRENT_LIST_DIR}/../../fs/fs.c
        ${CMAKE_CURRENT_LIST_DIR}/swio.c
        ${CMAKE_CURRENT_LIST_DIR}/../../tools/sechs/bridge.c
        ${CMAKE_CURRENT_LIST_DIR}/../../tools/sechs/ch32prog.c
        )

# The Pico SDK's flash routines refuse (hard_assert) any write beyond
# PICO_FLASH_SIZE_BYTES, which the Werkzeug board file sets to 1MB: a V3C's
# 4MB chip keeps the upper-half files at 2MB. BASIC reads the real size from
# the chip (layout.h) and stays inside it, so allow the largest it knows.
set(PICO_FLASH_SIZE_BYTES 16777216)
add_compile_definitions(PICO_FLASH_SIZE_BYTES=16777216)

pico_sdk_init()

pico_generate_pio_header(werkzeug ${CMAKE_CURRENT_LIST_DIR}/uart_tx.pio)

# 24 pins (PIN extension); files in fs.c's NOR flash mode, 4KB blocks
target_compile_definitions(werkzeug PRIVATE
        HW_PINS=24 FS_NOR FS_MAX_BLOCKS=512 HW_FILES_FS)

# Where the files go (layout.h). By default inside Werkzeug Toolbelt's
# active area, declared, so Toolbelt runs BASIC beside its other apps:
# 896KB on 4MB boards; -DWZ_FLASH_1MB=ON: 128KB, for Toolbelt on 1MB boards
# too. The same image runs without Toolbelt. -DWZ_TOOLBELT=OFF: the upper
# half of the flash (up to 2MB), as before Toolbelt; Toolbelt refuses it.
option(WZ_TOOLBELT "files where Werkzeug Toolbelt keeps them" ON)
option(WZ_FLASH_1MB "Toolbelt layout of 1MB boards (128KB of files)" OFF)
if (WZ_TOOLBELT)
        target_compile_definitions(werkzeug PRIVATE WZ_TOOLBELT=1)
        if (WZ_FLASH_1MB)
                target_compile_definitions(werkzeug PRIVATE WZ_FLASH_1MB=1)
        endif()
else()
        target_compile_definitions(werkzeug PRIVATE WZ_TOOLBELT=0)
endif()

# tusb_config.h: two USB serial ports (usb.c), not the SDK's USB stdio
target_include_directories(werkzeug PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(werkzeug PRIVATE pico_stdlib pico_unique_id
        hardware_flash hardware_sync hardware_adc hardware_pio hardware_uart
        tinyusb_device)

pico_enable_stdio_usb(werkzeug 0)
pico_enable_stdio_uart(werkzeug 0)

pico_add_extra_outputs(werkzeug)
