/**
 * @file main.cpp
 * @brief Main entry point for K-Thermocouple Reader
 */

#include <cstdio>
#include "stm32f4xx_hal.h"
#include "tusb.h"
#include "usb/usb_device.h"
#include "drivers/max6675.hpp"

// Clock configuration (defined in system_clock.c)
extern "C" void SystemClock_Config(void);

// MAX6675 thermocouple sensor (CS on PA0)
MAX6675 thermocouple1(GPIOA, GPIO_PIN_0);
MAX6675 thermocouple2(GPIOD, GPIO_PIN_11);
MAX6675 thermocouple3(GPIOC, GPIO_PIN_8);
MAX6675 thermocouple4(GPIOC, GPIO_PIN_9);

int main() {
    // Initialize HAL
    HAL_Init();

    // Configure system clock (168 MHz with 48 MHz USB clock)
    SystemClock_Config();

    // Initialize USB CDC
    usb_device_init();

    // Initialize MAX6675 thermocouple sensor
    thermocouple1.init();
    thermocouple2.init();
    thermocouple3.init();
    thermocouple4.init();

    uint32_t last_tick = 0;

    // Main loop
    while (true) {
        // Process USB events (must be called frequently)
        usb_device_task();

        // Send message every second (don't check DTR, just check if device is mounted)
        uint32_t now = HAL_GetTick();
        if (now - last_tick >= 300) {
            last_tick = now;

            // tud_mounted() checks if device is configured by host (more reliable than tud_cdc_connected)
            if (tud_mounted()) {
                char buf[80];
                int len;
                float temperature1, temperature2, temperature3, temperature4;
                thermocouple1.readTemperature(temperature1);
                thermocouple2.readTemperature(temperature2);
                thermocouple3.readTemperature(temperature3);
                thermocouple4.readTemperature(temperature4);
                len = snprintf(buf, sizeof(buf), "Temperature: %.2f %.2f %.2f %.2f C\r\n", temperature1, temperature2, temperature3, temperature4);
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

// Required by TinyUSB for timing
uint32_t board_millis(void) {
    return HAL_GetTick();
}

// SysTick interrupt handler
void SysTick_Handler(void) {
    HAL_IncTick();
}

// CDC callbacks - invoked when line state changes (DTR, RTS)
void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf;
    (void)dtr;
    (void)rts;
}

// CDC callback - invoked when line coding (baud rate, etc.) changes
void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* p_line_coding) {
    (void)itf;
    (void)p_line_coding;
}

} // extern "C"
