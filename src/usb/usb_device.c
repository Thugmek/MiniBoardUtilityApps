#include <stdio.h>
#include <stdarg.h>
#include "stm32f4xx_hal.h"
#include "tusb.h"

// USB OTG FS interrupt handler
void OTG_FS_IRQHandler(void) {
    tud_int_handler(0);
}

// Initialize USB GPIO and clocks
void usb_device_init(void) {
    // Enable clocks for USB and GPIO
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USB_OTG_FS_CLK_ENABLE();

    // Configure PA11 (USB_DM) and PA12 (USB_DP) as USB pins
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_11 | GPIO_PIN_12;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF10_OTG_FS;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // Configure USB OTG FS interrupt
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);

    // Initialize TinyUSB - this will configure the USB peripheral
    tusb_init();

    // AFTER tusb_init: Disable VBUS sensing
    // This is required when VBUS pin (PA9) is not connected to the USB connector
    // The bit positions in GCCFG register for STM32F4:
    // - Bit 16: PWRDWN (1 = PHY enabled, despite the confusing name)
    // - Bit 18: VBUSASEN (VBUS A-device sensing enable)
    // - Bit 19: VBUSBSEN (VBUS B-device sensing enable)
    // - Bit 21: NOVBUSSENS (VBUS sensing disable)
    USB_OTG_FS->GCCFG |= USB_OTG_GCCFG_NOVBUSSENS;
    USB_OTG_FS->GCCFG &= ~(USB_OTG_GCCFG_VBUSBSEN | USB_OTG_GCCFG_VBUSASEN);

    // Force device mode
    USB_OTG_FS->GUSBCFG |= USB_OTG_GUSBCFG_FDMOD;

    // Small delay for mode to take effect
    for (volatile int i = 0; i < 100000; i++) { __NOP(); }
}

// Call this periodically to process USB events
void usb_device_task(void) {
    tud_task();
}

// Check if USB CDC is connected and ready
bool usb_cdc_connected(void) {
    return tud_cdc_connected();
}

// Write string to USB CDC
void usb_cdc_write_string(const char* str) {
    if (tud_cdc_connected()) {
        tud_cdc_write_str(str);
        tud_cdc_write_flush();
    }
}

// Write formatted data to USB CDC
void usb_cdc_printf(const char* format, ...) {
    if (!tud_cdc_connected()) return;

    char buffer[256];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    if (len > 0) {
        tud_cdc_write(buffer, len);
        tud_cdc_write_flush();
    }
}
