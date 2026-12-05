// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "usb_main.h"
#include "wireless.h"

static bool usb_stopped = false;

void usb_start(void) {
    // The USB stack is already running at boot.
    if (!usb_stopped) {
        return;
    }
    usb_stopped = false;

    extern bool last_suspend_state;

    // The USB stack doesn't always set this after a restart.
    last_suspend_state = true;
    usb_power_connect();
    restart_usb_driver(&USBD1);
}

void usb_stop(void) {
    if (usb_stopped) {
        return;
    }
    usb_stopped = true;
    usbStop(&USBD1);
    usbDisconnectBus(&USBD1);
    usb_power_disconnect();
}

/**
 * Non-blocking version of QMK's USB suspend loop, which NO_USB_STARTUP_CHECK
 * turns off so the wireless task keeps running: power down once the host
 * suspends, and wake the host on key or knob activity.
 */
void usb_suspend_task(void) {
    static bool     powered_down = false;
    static uint32_t suspend_time = 0;

    // Leaving a suspended USB host is undone by the keyboard's host hooks.
    if (usb_stopped) {
        powered_down = false;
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
