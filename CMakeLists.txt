cmake_minimum_required(VERSION 3.22)

# Project configuration
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# App selection - determines which main.cpp and app-specific sources to use
set(APP "k-thermocouple" CACHE STRING "Application to build (k-thermocouple, extruder-test)")

# MCU configuration - can be overridden via -DMCU=...
set(MCU "STM32F407VG" CACHE STRING "Target MCU")
set(BOARD "GENERIC_F407" CACHE STRING "Target board")

# MCU-specific settings
if(MCU MATCHES "^STM32F407")
    set(MCU_FAMILY "STM32F4")
    set(MCU_FAMILY_LOWER "stm32f4")
    set(MCU_LINE "STM32F407xx")
    set(CPU_FLAGS "-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16")
    set(LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/device/stm32f4/linker/stm32f407vg.ld")
elseif(MCU MATCHES "^STM32F429")
    set(MCU_FAMILY "STM32F4")
    set(MCU_FAMILY_LOWER "stm32f4")
    set(MCU_LINE "STM32F429xx")
    set(CPU_FLAGS "-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16")
    set(LINKER_SCRIPT "${CMAKE_SOURCE_DIR}/src/device/stm32f4/linker/stm32f429vi.ld")
else()
    message(FATAL_ERROR "Unsupported MCU: ${MCU}")
endif()

# Validate APP selection
set(APP_DIR "${CMAKE_SOURCE_DIR}/src/apps/${APP}")
if(NOT EXISTS "${APP_DIR}")
    message(FATAL_ERROR "Unknown APP: ${APP}. Available apps: k-thermocouple, extruder-test")
endif()

project(${APP}
    VERSION 1.0.0
    LANGUAGES C CXX ASM
)

# Compiler flags
set(COMMON_FLAGS "${CPU_FLAGS} -ffunction-sections -fdata-sections -fno-common -fno-exceptions")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${COMMON_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${COMMON_FLAGS} -fno-rtti")
set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} ${CPU_FLAGS}")

# Debug/Release specific flags
set(CMAKE_C_FLAGS_DEBUG "-Og -g3 -ggdb")
set(CMAKE_CXX_FLAGS_DEBUG "-Og -g3 -ggdb")
set(CMAKE_C_FLAGS_RELEASE "-Os -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-Os -DNDEBUG")

# Linker flags
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} ${CPU_FLAGS} -T${LINKER_SCRIPT} -Wl,--gc-sections -Wl,-Map=${PROJECT_NAME}.map --specs=nano.specs --specs=nosys.specs -u _printf_float")

# MCU definition
add_compile_definitions(${MCU_LINE})
add_compile_definitions(USE_HAL_DRIVER)

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/usb
    ${CMAKE_SOURCE_DIR}/src/device/${MCU_FAMILY_LOWER}
    ${CMAKE_SOURCE_DIR}/lib/CMSIS/Include
    ${CMAKE_SOURCE_DIR}/lib/CMSIS/Device/ST/${MCU_FAMILY}xx/Include
    ${CMAKE_SOURCE_DIR}/lib/${MCU_FAMILY}xx_HAL_Driver/Inc
    ${CMAKE_SOURCE_DIR}/lib/tinyusb
)

# Source files - shared platform code (exclude apps directory)
file(GLOB_RECURSE HAL_SOURCES "lib/${MCU_FAMILY}xx_HAL_Driver/Src/*.c")
list(FILTER HAL_SOURCES EXCLUDE REGEX ".*_template\\.c$")
file(GLOB_RECURSE PLATFORM_SOURCES "src/*.c" "src/*.cpp")
list(FILTER PLATFORM_SOURCES EXCLUDE REGEX ".*/apps/.*")

# App-specific sources
file(GLOB_RECURSE APP_SOURCES "${APP_DIR}/*.c" "${APP_DIR}/*.cpp")

# TinyUSB sources
set(TINYUSB_SOURCES
    lib/tinyusb/tusb.c
    lib/tinyusb/common/tusb_fifo.c
    lib/tinyusb/device/usbd.c
    lib/tinyusb/device/usbd_control.c
    lib/tinyusb/class/cdc/cdc_device.c
    lib/tinyusb/portable/synopsys/dwc2/dcd_dwc2.c
)

# Startup file
set(STARTUP_FILE "${CMAKE_SOURCE_DIR}/src/device/stm32f4/startup_stm32f407xx.s")

# Create executable
add_executable(${PROJECT_NAME}
    ${PLATFORM_SOURCES}
    ${APP_SOURCES}
    ${HAL_SOURCES}
    ${TINYUSB_SOURCES}
    ${STARTUP_FILE}
)

# Set linker script dependency
set_target_properties(${PROJECT_NAME} PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS ${LINKER_SCRIPT}
)

# Post-build: generate binary and hex files
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.hex
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
    COMMENT "Building ${PROJECT_NAME}.bin and ${PROJECT_NAME}.hex"
)
