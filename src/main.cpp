/**
 * @file main.cpp
 * @brief Main entry point for K-Thermocouple Reader
 */

#include "stm32f4xx_hal.h"

// Prevent optimizer from removing test variables
volatile int result;

int main() {
    // Initialize HAL
    HAL_Init();

    // Simple test code
    int a = 1;
    int b = 2;
    int c = a + b;

    // Store result in volatile to prevent optimization
    result = c;

    // Main loop
    while (true) {
        // Application logic will go here
        __NOP();
    }

    return 0;
}

extern "C" {

/**
 * @brief System Clock Configuration
 *        Configures HSI as system clock source at 16 MHz (default)
 */
void SystemClock_Config(void) {
    // Using default HSI clock (16 MHz)
    // Can be extended to configure PLL for higher frequencies
}

/**
 * @brief SysTick interrupt handler
 */
void SysTick_Handler(void) {
    HAL_IncTick();
}

} // extern "C"
