cmake_minimum_required(VERSION 3.13)

# Treadmill Buddy Pro - native firmware for the Pimoroni Presto.
# See README.md for the toolchain setup (build.ps1 does it all).

set(PICO_BOARD pimoroni_presto)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
set(PICO_PLATFORM rp2350-arm-s)

include(pico_sdk_import.cmake)

project(treadmill_buddy_pro C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(PIMORONI_PICO_PATH ${CMAKE_CURRENT_LIST_DIR}/external/pimoroni-pico)
set(PRESTO_PATH ${CMAKE_CURRENT_LIST_DIR}/external/presto)

# Pimoroni headers are included as "common/..." and "libraries/..."
include_directories(${PIMORONI_PICO_PATH})
include(${PIMORONI_PICO_PATH}/common/pimoroni_bus.cmake)
include(${PIMORONI_PICO_PATH}/libraries/pico_graphics/pico_graphics.cmake)
include(${PRESTO_PATH}/drivers/st7701/st7701_presto.cmake)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/src/app/*.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/gfx/*.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/ui/*.cpp
)
file(GLOB HW_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/hw/*.cpp)

add_executable(treadmill_buddy_pro
    src/main.cpp
    ${APP_SOURCES}
    ${HW_SOURCES}
)

target_include_directories(treadmill_buddy_pro PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/src/config   # lwipopts.h
)

pico_generate_pio_header(treadmill_buddy_pro ${CMAKE_CURRENT_LIST_DIR}/src/hw/rf_tx.pio)
pico_generate_pio_header(treadmill_buddy_pro ${CMAKE_CURRENT_LIST_DIR}/src/hw/ws2812.pio)

target_compile_definitions(treadmill_buddy_pro PRIVATE
    PICO_STDIO_DEFAULT_CRLF=0
    PICO_STDIO_USB_ENABLE_RESET_VIA_BAUD_RATE=1
    PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=0
    PICO_STACK_SIZE=0x1000
    PICO_CORE1_STACK_SIZE=0x800
    PICO_HEAP_SIZE=0x1000
)

target_compile_options(treadmill_buddy_pro PRIVATE -Wall -Wno-unused-function -O2)

target_link_libraries(treadmill_buddy_pro
    pico_stdlib
    pico_multicore
    pico_aon_timer
    pico_unique_id
    hardware_pio
    hardware_dma
    hardware_pwm
    hardware_i2c
    hardware_flash
    hardware_sync
    st7701_presto
    pico_cyw43_arch_lwip_poll
    pico_lwip_sntp
)

pico_set_program_name(treadmill_buddy_pro "Treadmill Buddy Pro")
pico_set_program_version(treadmill_buddy_pro "2.0.0")
pico_enable_stdio_usb(treadmill_buddy_pro 1)
pico_enable_stdio_uart(treadmill_buddy_pro 0)
pico_add_extra_outputs(treadmill_buddy_pro)
