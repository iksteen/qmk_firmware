// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "usb_main.h"
#include "wireless.h"

extern host_driver_t chibios_driver;
extern host_driver_t wireless_driver;

static transport_t transport = TRANSPORT_USB;

static void wls_transport_enable(bool enable) {
    if (enable) {
        if (host_get_driver() != &wireless_driver) {
            host_set_driver(&wireless_driver);
            usb_device_state_set_protocol(USB_PROTOCOL_REPORT);
        }
    } else if (*md_getp_state() == MD_STATE_CONNECTED) {
        // Release everything on the host while this driver is still active.
        clear_keyboard();
    }
}

static void usb_transport_enable(bool enable) {
    if (enable) {
        if (host_get_driver() != &chibios_driver) {
            extern bool last_suspend_state;

            // The USB stack doesn't always set this after a restart.
            last_suspend_state = true;
            usb_power_connect();
            restart_usb_driver(&USBD1);
            host_set_driver(&chibios_driver);
        }
    } else {
        if (USB_DRIVER.state == USB_ACTIVE) {
            // Release everything on the host while this driver is still active.
            // (The ChibiOS driver doesn't accept NULL reports.)
            clear_keyboard();
        }

        usbStop(&USBD1);
        usbDisconnectBus(&USBD1);
        usb_power_disconnect();
    }
}

void set_transport(transport_t new_transport) {
    if (transport == new_transport) {
        return;
    }

    transport = new_transport;

    switch (transport) {
        case TRANSPORT_USB:
            wls_transport_enable(false);
            usb_transport_enable(true);
            break;
        case TRANSPORT_WLS:
            usb_transport_enable(false);
            wls_transport_enable(true);
            break;
        default:
            break;
    }
}

transport_t get_transport(void) {
    return transport;
}

/**
 * Non-blocking version of QMK's USB suspend loop, which NO_USB_STARTUP_CHECK
 * turns off so the wireless task keeps running: power down once the host
 * suspends, and wake the host on key or knob activity.
 */
void usb_suspend_task(void) {
    static bool     powered_down = false;
    static uint32_t suspend_time = 0;

    if (transport != TRANSPORT_USB) {
        if (powered_down) {
            // Left USB while it was suspended (e.g. cable pulled, then switched
            // to wireless): nothing else will undo the power-down.
            powered_down = false;
            suspend_wakeup_init();
        }
        return;
    }

    if (USB_DRIVER.state != USB_SUSPENDED) {
        // A host resume runs suspend_wakeup_init() from the USB stack.
        powered_down = false;
        return;
    }

    if (!powered_down) {
        powered_down = true;
        suspend_time = timer_read32();
        suspend_power_down();
        return;
    }

    // Bit 1 of the device status is "remote wakeup enabled" (set by the host).
    bool activity = last_input_activity_elapsed() < timer_elapsed32(suspend_time);
    if (activity && (USB_DRIVER.status & 2U)) {
        usbWakeupHost(&USB_DRIVER);
#if USB_SUSPEND_WAKEUP_DELAY > 0
        // Let hubs, KVMs and monitors settle before sending reports.
        wait_ms(USB_SUSPEND_WAKEUP_DELAY);
#endif
        suspend_time = timer_read32();
    }
}
