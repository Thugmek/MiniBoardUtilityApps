#include "stm32f4xx_hal.h"

/**
 * @brief Configure system clock for STM32F407
 *
 * Tries HSE first (8 MHz assumed), falls back to HSI (16 MHz) if HSE fails.
 *
 * Clock configuration (both HSE and HSI paths):
 * - SYSCLK = 168 MHz
 * - AHB = 168 MHz
 * - APB1 = 42 MHz
 * - APB2 = 84 MHz
 * - USB OTG FS = 48 MHz
 */
void SystemClock_Config(void) {
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    HAL_StatusTypeDef status;

    // Enable Power Control clock
    __HAL_RCC_PWR_CLK_ENABLE();

    // Configure voltage scaling for high performance
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    // Try HSE first (12 MHz crystal)
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLM = 12;     // VCO input = 12 MHz / 12 = 1 MHz
    RCC_OscInitStruct.PLL.PLLN = 336;    // VCO output = 1 MHz * 336 = 336 MHz
    RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;  // SYSCLK = 336 / 2 = 168 MHz
    RCC_OscInitStruct.PLL.PLLQ = 7;      // USB OTG FS = 336 / 7 = 48 MHz

    status = HAL_RCC_OscConfig(&RCC_OscInitStruct);

    if (status != HAL_OK) {
        // HSE failed, try HSI (16 MHz internal oscillator)
        RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
        RCC_OscInitStruct.HSEState = RCC_HSE_OFF;
        RCC_OscInitStruct.HSIState = RCC_HSI_ON;
        RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
        RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
        RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
        RCC_OscInitStruct.PLL.PLLM = 16;     // VCO input = 16 MHz / 16 = 1 MHz
        RCC_OscInitStruct.PLL.PLLN = 336;    // VCO output = 1 MHz * 336 = 336 MHz
        RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;  // SYSCLK = 336 / 2 = 168 MHz
        RCC_OscInitStruct.PLL.PLLQ = 7;      // USB OTG FS = 336 / 7 = 48 MHz

        if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
            // Both HSE and HSI failed - shouldn't happen
            while (1) {}
        }
    }

    // Configure system clock, AHB, APB1 and APB2 buses
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;   // HCLK = 168 MHz
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;    // APB1 = 42 MHz
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;    // APB2 = 84 MHz

    // Configure flash latency for 168 MHz (5 wait states)
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) {
        // Clock configuration failed
        while (1) {}
    }

    // Update SystemCoreClock variable
    SystemCoreClockUpdate();
}
