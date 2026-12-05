// Copyright 2024 QMK
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

// Raw HID (VIA) over the wireless module. Sending goes through the host driver:
// QMK core routes raw_hid_send() to the active driver's send_raw_hid, so the USB
// driver handles wired mode and wireless_driver.send_raw_hid handles wireless.

#ifdef RAW_ENABLE

#    include "quantum.h"
#    include "raw_hid.h"
#    include "usb_descriptor.h"
#    include "wireless.h"

void wireless_send_raw_hid(uint8_t *data, uint8_t length) {
    if (length != RAW_EPSIZE) {
        return;
    }

    md_send_raw(data, length);
}

void md_receive_raw_cb(uint8_t *data, uint8_t length) {
    raw_hid_receive(data, length);
}

#endif
