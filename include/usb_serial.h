/**
 * @file    usb_serial.h
 * @brief   Thin wrapper around LUFA CDC-ACM for Leonardo (ATmega32U4)
 *
 * Exposes four functions used by the main firmware:
 *   usb_serial_init()        Call once before sei()
 *   usb_serial_task()        Call every superloop iteration
 *   usb_serial_send(s)       Transmit a NUL-terminated string
 *   usb_serial_readline()    Returns pointer to completed line, or NULL
 */

#ifndef USB_SERIAL_H
#define USB_SERIAL_H

#include <stdbool.h>
#include <stdint.h>

/* LUFA configuration — must be defined before any LUFA include. */
#include "LUFAConfig.h"

#include "Descriptors.h"

#include <LUFA/Drivers/USB/USB.h>
#include <LUFA/Drivers/USB/Class/CDCClass.h>

/* Expose the CDC interface instance so LUFA callbacks can reach it. */
extern USB_ClassInfo_CDC_Device_t CDC_interface;

/**
 * @brief Initialise USB hardware and CDC class driver.
 *        Must be called before sei().
 */
void usb_serial_init(void);

/**
 * @brief Service USB and CDC tasks — call every superloop iteration.
 *        Handles enumeration, control requests, and data flushing.
 */
void usb_serial_task(void);

/**
 * @brief Transmit a NUL-terminated string over USB CDC (blocking).
 * @param s  String to send.
 */
void usb_serial_send(const char *s);

/**
 * @brief Check for a complete newline-terminated line from the host.
 *
 * Internally buffers incoming bytes.  When '\n' or '\r' is received the
 * line is NUL-terminated and a pointer to the internal buffer is returned.
 * The buffer is valid until the next call to usb_serial_readline().
 *
 * @return  Pointer to completed line, or NULL if no complete line yet.
 */
const char *usb_serial_readline(void);

/* =========================================================================
 * LUFA event callbacks — implemented in usb_serial.c, called by LUFA.
 * ========================================================================= */
void EVENT_USB_Device_Connect(void);
void EVENT_USB_Device_Disconnect(void);
void EVENT_USB_Device_ConfigurationChanged(void);
void EVENT_USB_Device_ControlRequest(void);

#endif /* USB_SERIAL_H */
