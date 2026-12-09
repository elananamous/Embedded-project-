# CSEN701 - Milestone 2 - Team 74 - "The Neural Calibrator"
# Driver test harness for all sensors and actuators.

cmake_minimum_required(VERSION 3.13)

# Board type.
#   "pico_w" : Raspberry Pi Pico W - full build including the Wi-Fi web interface
#   "pico"   : plain Pico (no Wi-Fi) - all drivers except the web interface
#   No pin changes between the two: GP23/24/25/29 (Wi-Fi chip) are left free.
#   NOTE: after changing this, delete the build folder so CMake re-reads it.
#   >>> Currently "pico" because the team is testing on a plain Pico.
#   >>> Switch to "pico_w" when the Pico W arrives (a pico_w build FREEZES a plain Pico).
set(PICO_BOARD pico CACHE STRING "Board type")

# Pull in the Pico SDK (uses the PICO_SDK_PATH environment/cache variable)
include(${CMAKE_CURRENT_LIST_DIR}/pico_sdk_import.cmake)

project(ms02_neural_calibrator C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(${PROJECT_NAME}
    main.c
    drivers/button.c
    drivers/servo.c
    drivers/dc_motor.c
    drivers/rgb_led.c
    drivers/fsr.c
    drivers/mic.c
    drivers/lcd1602.c
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/drivers
)

# INMP441 I2S microphone: PIO program -> generated header mic_i2s.pio.h
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/drivers/mic_i2s.pio)

# Strict warnings on our own code only
set_source_files_properties(main.c drivers/button.c drivers/servo.c drivers/dc_motor.c
    drivers/rgb_led.c drivers/fsr.c drivers/mic.c drivers/lcd1602.c
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

target_link_libraries(${PROJECT_NAME}
    pico_stdlib      # gpio, timing, stdio
    hardware_pwm     # servo, DC motor, RGB LED
    hardware_adc     # FSR
    hardware_pio     # INMP441 I2S microphone
    hardware_clocks  # read clk_sys to compute PWM dividers
    hardware_i2c     # 16x2 LCD backpack
)

# Wi-Fi web interface: only compiled for boards with the CYW43 Wi-Fi chip
# (PICO_CYW43_SUPPORTED is set automatically when PICO_BOARD is pico_w / pico2_w).
# On a plain Pico everything else still builds and runs; test mode 8 is simply absent.
if (PICO_CYW43_SUPPORTED)
    target_sources(${PROJECT_NAME} PRIVATE
        net/web_server.c
        net/dhcp_server.c
    )
    set_source_files_properties(net/web_server.c net/dhcp_server.c
        PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
    target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/net)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NC_HAS_WIFI=1)
    target_link_libraries(${PROJECT_NAME}
        pico_cyw43_arch_lwip_threadsafe_background   # Wi-Fi driver + lwIP, serviced in the background
    )
    message(STATUS "Neural Calibrator: Wi-Fi web interface ENABLED (${PICO_BOARD})")
else()
    message(STATUS "Neural Calibrator: board ${PICO_BOARD} has no Wi-Fi - web interface disabled")
endif()

# Debug output over USB serial (open a serial monitor at any baud rate)
pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

# Generate .uf2 / .bin / .hex / .map
pico_add_extra_outputs(${PROJECT_NAME})
