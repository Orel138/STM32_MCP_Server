cmake_minimum_required(VERSION 3.22)

# cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug
# cmake --build build

project(MCP_Server C ASM)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)
set(COMMON ${ROOT}/Projects/Common)
set(HAL ${ROOT}/Drivers/STM32H7xx_HAL_Driver)
set(RTOS ${ROOT}/Middlewares/Third_Party/FreeRTOS/kernel)
set(LWIP ${ROOT}/Middlewares/Third_Party/LwIP)
set(CJSON ${ROOT}/Middlewares/Third_Party/cJSON)
set(APP ${CMAKE_CURRENT_SOURCE_DIR})

set(HAL_MODULES
    hal hal_cortex hal_dma hal_dma_ex hal_eth hal_eth_ex hal_exti hal_flash hal_flash_ex
    hal_gpio hal_hsem hal_i2c hal_i2c_ex hal_mdma hal_pwr hal_pwr_ex hal_rcc
    hal_rcc_ex hal_rng hal_rng_ex hal_tim hal_tim_ex hal_uart hal_uart_ex)

set(HAL_SOURCES "")
foreach(module ${HAL_MODULES})
    list(APPEND HAL_SOURCES ${HAL}/Src/stm32h7xx_${module}.c)
endforeach()

file(GLOB LWIP_SOURCES
    ${LWIP}/src/core/*.c
    ${LWIP}/src/core/ipv4/*.c
    ${LWIP}/src/api/*.c)
list(APPEND LWIP_SOURCES
    ${LWIP}/src/netif/ethernet.c
    ${LWIP}/src/apps/sntp/sntp.c
    ${LWIP}/src/apps/mdns/mdns.c
    ${LWIP}/src/apps/mdns/mdns_domain.c
    ${LWIP}/src/apps/mdns/mdns_out.c
    ${LWIP}/contrib/ports/freertos/sys_arch.c)

set(RTOS_SOURCES
    ${RTOS}/event_groups.c
    ${RTOS}/list.c
    ${RTOS}/queue.c
    ${RTOS}/stream_buffer.c
    ${RTOS}/tasks.c
    ${RTOS}/timers.c
    ${RTOS}/portable/MemMang/heap_4.c
    ${RTOS}/portable/GCC/ARM_CM7/r0p1/port.c)

file(GLOB APP_SOURCES
    ${APP}/Core/Src/*.c
    ${APP}/LWIP/App/*.c
    ${APP}/LWIP/Target/*.c
    ${COMMON}/cli/*.c
    ${COMMON}/mcp_server/*.c
    ${COMMON}/lwip_port/*.c)

list(APPEND APP_SOURCES
    ${APP}/STM32CubeIDE/Application/User/Core/syscalls.c
    ${APP}/STM32CubeIDE/Application/User/Core/sysmem.c
    ${APP}/STM32CubeIDE/Application/User/Startup/startup_stm32h743zitx.s
    ${ROOT}/Drivers/BSP/Components/lan8742/lan8742.c
    ${CJSON}/cJSON.c)

add_executable(${PROJECT_NAME} ${APP_SOURCES} ${HAL_SOURCES} ${RTOS_SOURCES} ${LWIP_SOURCES})

target_compile_definitions(${PROJECT_NAME} PRIVATE
    USE_HAL_DRIVER
    STM32H743xx
    USE_PWR_LDO_SUPPLY
    $<$<CONFIG:Debug>:DEBUG>)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${APP}/Core/Inc
    ${APP}/LWIP/App
    ${APP}/LWIP/Target
    ${COMMON}/cli
    ${COMMON}/config
    ${COMMON}/mcp_server
    ${CJSON}
    ${COMMON}/lwip_port
    ${HAL}/Inc
    ${HAL}/Inc/Legacy
    ${ROOT}/Drivers/CMSIS/Device/ST/STM32H7xx/Include
    ${ROOT}/Drivers/CMSIS/Include
    ${ROOT}/Drivers/BSP/Components/lan8742
    ${RTOS}/include
    ${RTOS}/portable/GCC/ARM_CM7/r0p1
    ${LWIP}/src/include
    ${LWIP}/contrib/ports/freertos/include)

target_compile_options(${PROJECT_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11 -Wall>)

target_link_options(${PROJECT_NAME} PRIVATE
    -T${APP}/STM32CubeIDE/STM32H743ZITX_FLASH.ld
    -Wl,-Map=${PROJECT_NAME}.map,--cref
    -Wl,--print-memory-usage)

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>)
