#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

//--------------------------------------------------------------------
// COMMON CONFIGURATION
//--------------------------------------------------------------------

#define CFG_TUSB_MCU                OPT_MCU_STM32F4
#define CFG_TUSB_OS                 OPT_OS_NONE
#define CFG_TUSB_DEBUG              0

// Enable Device stack
#define CFG_TUD_ENABLED             1

// RHPort number used for device (0 = USB-FS on STM32F407)
#define BOARD_TUD_RHPORT            0

// RHPort max operational speed
#define BOARD_TUD_MAX_SPEED         OPT_MODE_FULL_SPEED

// Device mode with rhport and target speed
#define CFG_TUSB_RHPORT0_MODE       (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

// Memory alignment for DMA
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__ ((aligned(4)))

//--------------------------------------------------------------------
// DEVICE CONFIGURATION
//--------------------------------------------------------------------

#define CFG_TUD_ENDPOINT0_SIZE      64

//--------------------------------------------------------------------
// CDC CLASS CONFIGURATION
//--------------------------------------------------------------------

#define CFG_TUD_CDC                 1
#define CFG_TUD_CDC_RX_BUFSIZE      256
#define CFG_TUD_CDC_TX_BUFSIZE      1024

// CDC Endpoint buffer size (for FS, max is 64)
#define CFG_TUD_CDC_EP_BUFSIZE      64

//--------------------------------------------------------------------
// OTHER CLASS DRIVERS (disabled)
//--------------------------------------------------------------------

#define CFG_TUD_MSC                 0
#define CFG_TUD_HID                 0
#define CFG_TUD_MIDI                0
#define CFG_TUD_VENDOR              0

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H */
