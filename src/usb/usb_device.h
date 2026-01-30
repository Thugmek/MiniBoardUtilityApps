#ifndef USB_DEVICE_H
#define USB_DEVICE_H

#include <stdbool.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

// Initialize USB device (CDC)
void usb_device_init(void);

// Process USB events - call this in main loop
void usb_device_task(void);

// Check if USB CDC is connected
bool usb_cdc_connected(void);

// Write string to USB CDC
void usb_cdc_write_string(const char* str);

// Write formatted output to USB CDC
void usb_cdc_printf(const char* format, ...);

#ifdef __cplusplus
}
#endif

#endif /* USB_DEVICE_H */
