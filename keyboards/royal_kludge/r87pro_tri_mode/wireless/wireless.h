// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "connection.h"
#include "usb.h"
#include "lowpower.h"
#include "module.h"
#include "smsg.h"

// Bluetooth devices the module remembers, selected as profiles of the Bluetooth host (at most 5).
#ifndef WIRELESS_BT_PROFILES
#    define WIRELESS_BT_PROFILES 3
#endif

/**
 * Register the module's Bluetooth and 2.4 GHz connection hosts. Call before the
 * first host_task(), e.g. from keyboard_post_init_kb().
 *
 * \param bt_profile The Bluetooth profile to start with, e.g. restored from EEPROM.
 */
void wireless_init(uint8_t bt_profile);

/**
 * The module has booted: switch it to the active host. Until then, host changes
 * aren't passed on to the module.
 */
void wireless_start(void);

void wireless_task(void);

/**
 * Call from host_connect_active_driver_kb(): USB runs only while it's the
 * active host, and the module idles unless a wireless host is active.
 */
void wireless_host_connected(connection_host_t host);

// Ask the module to reconnect to the active host's device.
void wireless_reconnect(void);

// Whether a wireless host is the active host.
bool wireless_is_active(void);

// Whether the module is pairing, or about to after an unpair.
bool wireless_is_pairing(void);

// Called when the Bluetooth profile changes, e.g. to save it.
void wireless_bt_profile_changed_kb(uint8_t profile);

#ifdef RAW_ENABLE
void wireless_send_raw_hid(uint8_t *data, uint8_t length);
#endif
