/**
 * @file main.cpp
 * @brief Main entry point for Extruder Test
 */

#include <cstdio>
#include "stm32f4xx_hal.h"
#include "tusb.h"
#include "usb/usb_device.h"
#include "drivers/tmc2209.hpp"

// Clock configuration (defined in system_clock.c)
extern "C" void SystemClock_Config(void);

TMC2209 stepper(
    {GPIOD, GPIO_PIN_4},   // step
    {GPIOD, GPIO_PIN_15},  // dir
    {GPIOD, GPIO_PIN_2},   // en
    USART2,                 // UART peripheral
    {GPIOD, GPIO_PIN_5},   // pdn_uart pin
    GPIO_AF7_USART2,        // UART alternate function
    TIM3,                   // step timer
    {GPIOE, GPIO_PIN_3}    // diag
);

int main() {
    HAL_Init();
    SystemClock_Config();
    usb_device_init();
    stepper.init();
    stepper.setMotorCurrent(800, 400); // 800mA run current, 400mA hold current
    stepper.setMicrosteps(16); // 1/16 microstepping
    stepper.enable();
    stepper.move(20000, Direction::Forward, 8000); // Move 2000 steps forward at 1000 steps/s

    uint32_t last_tick = 0;

    while (true) {
        usb_device_task();

        uint32_t now = HAL_GetTick();
        if (now - last_tick >= 100) {
            last_tick = now;

            if (tud_mounted()) {
                char buf[64];
                int len = snprintf(buf, sizeof(buf), "Extruder moving: %i s\r\n", stepper.isMoving());
                if (len > 0) {
                    tud_cdc_write(buf, len);
                    tud_cdc_write_flush();
                }
            }
        }
    }

    return 0;
}

extern "C" {

uint32_t board_millis(void) {
    return HAL_GetTick();
}

void SysTick_Handler(void) {
    HAL_IncTick();
}

void TIM3_IRQHandler(void) {
    stepper.stepISR();
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf;
    (void)dtr;
    (void)rts;
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* p_line_coding) {
    (void)itf;
    (void)p_line_coding;
}

} // extern "C"
