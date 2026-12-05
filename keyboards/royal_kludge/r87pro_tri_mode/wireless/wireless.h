// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "transport.h"
#include "lowpower.h"
#include "module.h"
#include "smsg.h"

void    wireless_init(void);
void    wireless_task(void);
void    wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset);
uint8_t wireless_get_current_devs(void);

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);
void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset);

#ifdef RAW_ENABLE
void wireless_send_raw_hid(uint8_t *data, uint8_t length);
#endif
