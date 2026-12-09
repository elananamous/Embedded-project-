# CSEN701 - Milestone 3 - Team 74 - "The Neural Calibrator"
# Complete station: FreeRTOS tasks + Wi-Fi web interface + AI riddle unlock.
#
# Build (from this folder):
#   cmake -S . -B build -G "MinGW Makefiles" -DFREERTOS_KERNEL_PATH=C:/VSARM/sdk/pico/FreeRTOS-Kernel
#   cmake --build build
# Flash: copy build/ms03_neural_calibrator.uf2 to the Pico W in BOOTSEL mode.

cmake_minimum_required(VERSION 3.13)

# Raspberry Pi Pico W (the Wi-Fi chip is required for the web interface).
# A plain Pico build (-DPICO_BOARD=pico, e.g. in build_plain/) leaves out the
# network and is driven by serial keys instead - handy for bench tests.
set(PICO_BOARD pico_w CACHE STRING "Board type")

# Pico SDK and FreeRTOS kernel (both must come before project()).
include(${CMAKE_CURRENT_LIST_DIR}/pico_sdk_import.cmake)
if (NOT FREERTOS_KERNEL_PATH AND DEFINED ENV{FREERTOS_KERNEL_PATH})
    set(FREERTOS_KERNEL_PATH $ENV{FREERTOS_KERNEL_PATH})
endif()
if (NOT FREERTOS_KERNEL_PATH)
    set(FREERTOS_KERNEL_PATH C:/VSARM/sdk/pico/FreeRTOS-Kernel)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/FreeRTOS_Kernel_import.cmake)

project(ms03_neural_calibrator C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(APP_SOURCES
    main.c
    app/game_logic.c
    app/wav.c
    app/app_ipc.c
    app/control_task.c
    app/sensor_task.c
    app/actuator_task.c
    app/display_task.c
    app/audio_task.c
    drivers/button.c
    drivers/servo.c
    drivers/dc_motor.c
    drivers/rgb_led.c
    drivers/fsr.c
    drivers/mic.c
    drivers/lcd1602.c
)

add_executable(${PROJECT_NAME} ${APP_SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/drivers
    ${CMAKE_CURRENT_LIST_DIR}/app
    ${CMAKE_CURRENT_LIST_DIR}/net
    ${CMAKE_CURRENT_BINARY_DIR}/generated_page
)

# The web page: net/web_page.html -> generated_page/web_page.h (a C string),
# regenerated whenever the HTML changes.
set(PAGE_HTML ${CMAKE_CURRENT_LIST_DIR}/net/web_page.html)
set(PAGE_H    ${CMAKE_CURRENT_BINARY_DIR}/generated_page/web_page.h)
add_custom_command(
    OUTPUT  ${PAGE_H}
    COMMAND ${CMAKE_COMMAND} -DIN=${PAGE_HTML} -DOUT=${PAGE_H} -P ${CMAKE_CURRENT_LIST_DIR}/cmake/embed_page.cmake
    DEPENDS ${PAGE_HTML} ${CMAKE_CURRENT_LIST_DIR}/cmake/embed_page.cmake
    COMMENT "Embedding web_page.html"
)
add_custom_target(web_page_h DEPENDS ${PAGE_H})
add_dependencies(${PROJECT_NAME} web_page_h)

# INMP441 I2S microphone: PIO program -> generated header mic_i2s.pio.h
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/drivers/mic_i2s.pio)

# Strict warnings on our own code only
set_source_files_properties(${APP_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")


target_link_libraries(${PROJECT_NAME}
    pico_stdlib                         # gpio, timing, stdio
    hardware_pwm                        # servo, DC motor, RGB LED
    hardware_adc                        # FSR
    hardware_pio                        # INMP441 I2S microphone
    hardware_dma                        # microphone recording without the CPU
    hardware_clocks                     # PWM dividers
    hardware_i2c                        # 16x2 LCD
    FreeRTOS-Kernel-Heap4               # FreeRTOS kernel + heap_4 allocator
)

# Wi-Fi web interface: only for boards with the CYW43 chip (Pico W / Pico 2 W).
if (PICO_CYW43_SUPPORTED)
    set(NET_SOURCES net/web_server.c net/dhcp_server.c)
    target_sources(${PROJECT_NAME} PRIVATE ${NET_SOURCES})
    set_source_files_properties(${NET_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
    target_compile_definitions(${PROJECT_NAME} PRIVATE NC_HAS_WIFI=1 CYW43_TASK_STACK_SIZE=1024)
    target_link_libraries(${PROJECT_NAME} pico_cyw43_arch_lwip_sys_freertos)
    message(STATUS "Neural Calibrator: Wi-Fi web interface ENABLED (${PICO_BOARD})")
else()
    message(STATUS "Neural Calibrator: ${PICO_BOARD} has no Wi-Fi - serial keys only")
endif()

# Debug output over USB serial
pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

pico_add_extra_outputs(${PROJECT_NAME})
