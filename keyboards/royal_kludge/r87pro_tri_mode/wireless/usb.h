// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Stop the USB peripheral and drop off the bus, or come back. Driven by which
// connection host is active.
void usb_start(void);
void usb_stop(void);
void usb_suspend_task(void);

// Switch the USB D+ pull-up; provided by the keyboard.
void usb_power_connect(void);
void usb_power_disconnect(void);
