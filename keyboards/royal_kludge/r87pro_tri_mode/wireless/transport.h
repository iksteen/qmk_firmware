// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdbool.h>

typedef enum {
    TRANSPORT_NONE,
    TRANSPORT_USB,
    TRANSPORT_WLS,
} transport_t;

void        set_transport(transport_t new_transport);
transport_t get_transport(void);
void        usb_suspend_task(void);

// Switch the USB D+ pull-up; provided by the keyboard.
void usb_power_connect(void);
void usb_power_disconnect(void);
