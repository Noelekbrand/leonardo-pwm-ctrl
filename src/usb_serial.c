/**
 * @file    usb_serial.c
 * @brief   LUFA CDC-ACM wrapper implementation for Arduino Leonardo
 *
 * Provides a simple blocking send and line-buffered receive interface
 * on top of LUFA's CDC Device Class driver.
 */

#include "usb_serial.h"
#include <string.h>
#include <avr/interrupt.h>

/* =========================================================================
 * Private constants
 * ========================================================================= */

/** Maximum length of an incoming line (including NUL terminator). */
#define LINE_BUF_LEN   64U

/* =========================================================================
 * LUFA CDC interface descriptor
 *
 * This structure tells LUFA which endpoints to use for the CDC class.
 * Endpoint numbers and sizes must match the USB descriptors in
 * Descriptors.c (provided by LUFA's CDC Device example — copy those
 * files verbatim into src/).
 * ========================================================================= */
USB_ClassInfo_CDC_Device_t CDC_interface = {
    .Config = {
        .ControlInterfaceNumber   = 0,
        .DataINEndpoint           = {
            .Address              = (ENDPOINT_DIR_IN  | 2),
            .Size                 = 16,
            .Banks                = 1,
        },
        .DataOUTEndpoint          = {
            .Address              = (ENDPOINT_DIR_OUT | 3),
            .Size                 = 16,
            .Banks                = 1,
        },
        .NotificationEndpoint     = {
            .Address              = (ENDPOINT_DIR_IN  | 1),
            .Size                 = 8,
            .Banks                = 1,
        },
    },
};

/* =========================================================================
 * Private state
 * ========================================================================= */

/** Incoming line buffer. */
static char    s_line_buf[LINE_BUF_LEN];
static uint8_t s_line_head = 0;
static bool    s_line_ready = false;

/* =========================================================================
 * Public API
 * ========================================================================= */

void usb_serial_init(void)
{
    USB_Init();
}

void usb_serial_task(void)
{
    /* Drain incoming bytes into line buffer. */
    int16_t byte;
    while ((byte = CDC_Device_ReceiveByte(&CDC_interface)) >= 0) {
        char c = (char)byte;

        if (c == '\n' || c == '\r') {
            if (s_line_head > 0 && !s_line_ready) {
                s_line_buf[s_line_head] = '\0';
                s_line_head  = 0;
                s_line_ready = true;
            }
        } else {
            if (!s_line_ready && s_line_head < (LINE_BUF_LEN - 1U)) {
                s_line_buf[s_line_head++] = c;
            }
        }
    }

    /* Run LUFA housekeeping — must be called every loop. */
    CDC_Device_USBTask(&CDC_interface);
    USB_USBTask();
}

void usb_serial_send(const char *s)
{
    /* Only transmit when the host has opened the virtual COM port. */
    if (USB_DeviceState != DEVICE_STATE_Configured) {
        return;
    }
    CDC_Device_SendString(&CDC_interface, s);
    CDC_Device_Flush(&CDC_interface);
}

const char *usb_serial_readline(void)
{
    if (!s_line_ready) {
        return NULL;
    }
    s_line_ready = false;
    return s_line_buf;
}

/* =========================================================================
 * LUFA event callbacks
 * ========================================================================= */

void EVENT_USB_Device_Connect(void) {}
void EVENT_USB_Device_Disconnect(void) {}

void EVENT_USB_Device_ConfigurationChanged(void)
{
    CDC_Device_ConfigureEndpoints(&CDC_interface);
}

void EVENT_USB_Device_ControlRequest(void)
{
    CDC_Device_ProcessControlRequest(&CDC_interface);
}
