# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.1.1)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.1.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.13)

# Waveshare RP2350-Touch-AMOLED-1.8 (RP2350A, 16 MB flash)
set(PICO_BOARD pico2 CACHE STRING "Board type")
set(PICO_PLATFORM rp2350-arm-s CACHE STRING "Platform")

include(pico_sdk_import.cmake)

project(touch_typer C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

# Board revision: 0 = autodetect via touch controller (default),
# 1 = V1 (SH8601 + FT3168), 2 = V2 (CO5300 + CST820)
set(BOARD_VERSION 0 CACHE STRING "0=auto, 1=V1, 2=V2")

# ---------------------------------------------------------------------------
# Config: config/macros.json is local-only (git-ignored). If it does not exist
# yet, the committed example is used so the project still builds.
# ---------------------------------------------------------------------------
set(MACROS_JSON   ${CMAKE_CURRENT_SOURCE_DIR}/config/macros.json)
set(MACROS_EXAMPLE ${CMAKE_CURRENT_SOURCE_DIR}/config/macros.example.json)
if(EXISTS ${MACROS_JSON})
    set(MACROS_SRC ${MACROS_JSON})
else()
    message(WARNING "config/macros.json not found - building with config/macros.example.json.\n"
                    "Copy it: cp config/macros.example.json config/macros.json")
    set(MACROS_SRC ${MACROS_EXAMPLE})
endif()
# Re-run configure when files are added to config/ (e.g. macros.json created)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/config)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(
    OUTPUT  ${GEN_DIR}/macros_config.h
    COMMAND ${CMAKE_COMMAND} -E make_directory ${GEN_DIR}
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_config.py
            ${MACROS_SRC} ${GEN_DIR}/macros_config.h
    DEPENDS ${MACROS_SRC} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_config.py
    COMMENT "Generating macros_config.h from ${MACROS_SRC}"
)
add_custom_target(macros_config DEPENDS ${GEN_DIR}/macros_config.h)

add_executable(touch_typer
    src/main.c
    src/display.c
    src/touch.c
    src/gfx.c
    src/ui.c
    src/eyes.c
    src/settings.c
    src/crypto.c
    src/vault.c
    src/slot.c
    src/imu.c
    src/tilt.c
    src/dial.c
    src/keyboard.c
    src/layouts.c
    src/usb_descriptors.c
    src/fonts/font20.c
    src/fonts/font24.c
)
add_dependencies(touch_typer macros_config)

pico_generate_pio_header(touch_typer ${CMAKE_CURRENT_SOURCE_DIR}/src/qspi.pio)

target_include_directories(touch_typer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/fonts
    ${GEN_DIR}
)
target_compile_definitions(touch_typer PRIVATE
    BOARD_VERSION=${BOARD_VERSION}
    PICO_FLASH_SIZE_BYTES=16777216   # 16 MB on this board (pico2 default is 4 MB)
)
target_compile_options(touch_typer PRIVATE -Wall -Wextra -Wno-unused-parameter)

target_link_libraries(touch_typer PRIVATE
    pico_stdlib
    hardware_pio
    hardware_dma
    hardware_i2c
    hardware_flash
    pico_rand
    tinyusb_device
    pico_unique_id
)

# USB is used for the HID keyboard only; debug output goes to UART0.
pico_enable_stdio_usb(touch_typer 0)
pico_enable_stdio_uart(touch_typer 1)

pico_add_extra_outputs(touch_typer)
