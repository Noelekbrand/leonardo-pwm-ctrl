/**
 * @file    Descriptors.h
 * @brief   USB CDC-ACM descriptor definitions for Arduino Leonardo
 *
 * Endpoint layout:
 *   EP1 IN  (Notification, 8 bytes)   — CDC control
 *   EP2 IN  (Data IN,     16 bytes)   — host reads from Leonardo
 *   EP3 OUT (Data OUT,    16 bytes)   — host writes to Leonardo
 */

#ifndef DESCRIPTORS_H
#define DESCRIPTORS_H

#include <avr/pgmspace.h>
#include <LUFA/Drivers/USB/USB.h>
#include <LUFA/Drivers/USB/Class/CDCClass.h>

/* ---- Endpoint addresses -------------------------------------------------- */
#define CDC_NOTIFICATION_EPADDR   (ENDPOINT_DIR_IN  | 1)
#define CDC_TX_EPADDR             (ENDPOINT_DIR_IN  | 2)
#define CDC_RX_EPADDR             (ENDPOINT_DIR_OUT | 3)

/* ---- Endpoint sizes (bytes) ---------------------------------------------- */
#define CDC_NOTIFICATION_EPSIZE   8
#define CDC_TXRX_EPSIZE           16

/* ---- Interface numbers --------------------------------------------------- */
#define INTERFACE_ID_CDC_CCI      0   /* Communication Class Interface */
#define INTERFACE_ID_CDC_DCI      1   /* Data Class Interface          */

/* ---- String descriptor indices ------------------------------------------- */
#define STRING_ID_Language        0
#define STRING_ID_Manufacturer    1
#define STRING_ID_Product         2

/* ---- Combined configuration + interface descriptor structure ------------- */
typedef struct {
    USB_Descriptor_Configuration_Header_t Config;

    /* CDC Control Interface */
    USB_Descriptor_Interface_t            CDC_CCI_Interface;
    USB_CDC_Descriptor_FunctionalHeader_t CDC_Functional_Header;
    USB_CDC_Descriptor_FunctionalACM_t    CDC_Functional_ACM;
    USB_CDC_Descriptor_FunctionalUnion_t  CDC_Functional_Union;
    USB_Descriptor_Endpoint_t            CDC_NotificationEndpoint;

    /* CDC Data Interface */
    USB_Descriptor_Interface_t            CDC_DCI_Interface;
    USB_Descriptor_Endpoint_t            CDC_DataOutEndpoint;
    USB_Descriptor_Endpoint_t            CDC_DataInEndpoint;
} USB_Descriptor_Configuration_t;

/* Required LUFA callback */
uint16_t CALLBACK_USB_GetDescriptor(const uint16_t wValue,
                                    const uint16_t wIndex,
                                    const void** const DescriptorAddress)
                                    ATTR_WARN_UNUSED_RESULT ATTR_NON_NULL_PTR_ARG(3);

#endif /* DESCRIPTORS_H */
