// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "wireless.h"

static uint8_t wls_devs   = DEVS_USB; // the device the module is switched to
static uint8_t bt_profile = 0;
static bool    started    = false;
static bool    pairing    = false;

void last_matrix_activity_trigger(void);

// Switch the module to a device. `reset` clears the pairing on that slot and starts pairing.
static void wireless_switch(uint8_t devs, bool reset) {
    if (wls_devs != devs || reset) {
        *md_getp_state()     = MD_STATE_DISCONNECTED;
        *md_getp_indicator() = 0;
    }
    wls_devs = devs;
    pairing  = reset;

    if (started) {
        last_matrix_activity_trigger();
        md_devs_change(devs, reset);
    }
}

void wireless_reconnect(void) {
    wireless_switch(wls_devs, false);
}

bool wireless_is_active(void) {
    return wls_devs != DEVS_USB;
}

bool wireless_is_pairing(void) {
    if (*md_getp_state() == MD_STATE_CONNECTED) {
        pairing = false;
    }
    return wireless_is_active() && (pairing || *md_getp_state() == MD_STATE_PAIRING);
}

static bool wireless_ready_to_send(void) {
    if (*md_getp_state() == MD_STATE_PAIRING) {
        return false;
    }

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_reconnect();
        return false;
    }

    return true;
}

static uint8_t wireless_keyboard_leds(void) {
    if (*md_getp_state() == MD_STATE_CONNECTED) {
        return *md_getp_indicator();
    }

    return 0;
}

static void wireless_send_keyboard(report_keyboard_t *report) {
    uint8_t wls_report_kb[MD_SND_CMD_KB_LEN] = {0};

    if (!wireless_ready_to_send()) {
        return;
    }

    if (report != NULL) {
        memcpy(wls_report_kb, (uint8_t *)report, sizeof(wls_report_kb));
    }
    md_send_kb(wls_report_kb);
}

/*
 * The module has no protocol flag, so NKRO is emulated: the first six keys are
 * sent in a boot keyboard report and only the overflow goes into the NKRO
 * report.
 */
static void wireless_send_nkro(report_nkro_t *report) {
    static report_keyboard_t temp_report_keyboard                 = {0};
    uint8_t                  wls_report_nkro[MD_SND_CMD_NKRO_LEN] = {0};

    if (!wireless_ready_to_send()) {
        return;
    }

    if (report != NULL) {
        report_nkro_t temp_report_nkro = *report;
        uint8_t       key_count        = 0;

        temp_report_keyboard.mods = temp_report_nkro.mods;
        for (uint8_t i = 0; i < NKRO_REPORT_BITS; i++) {
            key_count += __builtin_popcount(temp_report_nkro.bits[i]);
        }

        // Drop released keys from the boot report.
        for (uint8_t i = 0; i < KEYBOARD_REPORT_KEYS && temp_report_keyboard.keys[i]; i++) {
            uint8_t usageid = 0x00;
            uint8_t n;

            for (uint8_t c = 0; c < key_count; c++) {
                for (n = 0; n < NKRO_REPORT_BITS && !temp_report_nkro.bits[n]; n++) {
                }
                usageid = (n << 3) | biton(temp_report_nkro.bits[n]);
                del_key_bit(&temp_report_nkro, usageid);
                if (usageid == temp_report_keyboard.keys[i]) {
                    break;
                }
            }

            if (usageid != temp_report_keyboard.keys[i]) {
                temp_report_keyboard.keys[i] = 0x00;
            }
        }

        // Fill free boot report slots first, put the rest in the NKRO report.
        temp_report_nkro = *report;

        for (uint8_t i = 0; i < key_count; i++) {
            uint8_t usageid;
            uint8_t idx, n = 0;

            for (n = 0; n < NKRO_REPORT_BITS && !temp_report_nkro.bits[n]; n++) {
            }
            usageid = (n << 3) | biton(temp_report_nkro.bits[n]);
            del_key_bit(&temp_report_nkro, usageid);

            for (idx = 0; idx < KEYBOARD_REPORT_KEYS; idx++) {
                if (temp_report_keyboard.keys[idx] == usageid) {
                    break;
                }
                if (temp_report_keyboard.keys[idx] == 0x00) {
                    temp_report_keyboard.keys[idx] = usageid;
                    break;
                }
            }

            if (idx == KEYBOARD_REPORT_KEYS && (usageid < (MD_SND_CMD_NKRO_LEN * 8))) {
                wls_report_nkro[usageid / 8] |= 0x01 << (usageid % 8);
            }
        }
    } else {
        memset(&temp_report_keyboard, 0, sizeof(temp_report_keyboard));
    }

    // Flush the queue so the boot report and the NKRO report arrive together.
    while (smsg_is_busy()) {
        md_main_task();
    }
    wireless_send_keyboard(&temp_report_keyboard);
    md_send_nkro(wls_report_nkro);
}

static void wireless_send_mouse(report_mouse_t *report) {
    typedef struct {
        uint8_t buttons;
        int8_t  x;
        int8_t  y;
        int8_t  z;
        int8_t  h;
    } PACKED wls_report_mouse_t;

    wls_report_mouse_t wls_report_mouse = {0};

    if (!wireless_ready_to_send()) {
        return;
    }

    if (report != NULL) {
        wls_report_mouse.buttons = report->buttons;
        wls_report_mouse.x       = report->x;
        wls_report_mouse.y       = report->y;
        wls_report_mouse.z       = report->h;
        wls_report_mouse.h       = report->v;
    }

    md_send_mouse((uint8_t *)&wls_report_mouse);
}

static void wireless_send_extra(report_extra_t *report) {
    if (!wireless_ready_to_send() || report == NULL) {
        return;
    }

    uint16_t usage = report->usage;

    switch (usage) {
        case SYSTEM_POWER_DOWN:
        case SYSTEM_SLEEP:
        case SYSTEM_WAKE_UP:
            usage = 0x01 << (usage - SYSTEM_POWER_DOWN);
            md_send_system((uint8_t *)&usage);
            break;
        default:
            md_send_consumer((uint8_t *)&usage);
            break;
    }
}

static bool wireless_is_connected(void) {
    return *md_getp_state() == MD_STATE_CONNECTED;
}

// The module takes NKRO reports regardless of the USB protocol.
static bool wireless_can_send_nkro(void) {
    return true;
}

/* Bluetooth: one profile per device the module remembers. */

static void bt_connect(void) {
    wireless_switch(DEVS_BT1 + bt_profile, false);
}

static uint8_t bt_get_profile(void) {
    return bt_profile;
}

static void bt_set_profile(uint8_t profile) {
    if (profile == bt_profile) {
        return;
    }
    bt_profile = profile;
    if (wls_devs >= DEVS_BT1 && wls_devs <= DEVS_BT5) {
        bt_connect();
    }
    wireless_bt_profile_changed_kb(profile);
}

static void bt_unpair(void) {
    wireless_switch(DEVS_BT1 + bt_profile, true);
}

/* 2.4 GHz dongle */

static void p2g4_connect(void) {
    wireless_switch(DEVS_2G4, false);
}

static void p2g4_unpair(void) {
    wireless_switch(DEVS_2G4, true);
}

// Both hosts send through the module, which knows which device it's switched to.
static host_driver_t bt_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid = wireless_send_raw_hid,
#endif
    .is_connected  = wireless_is_connected,
    .can_send_nkro = wireless_can_send_nkro,
    .connect       = bt_connect,
    .profile_count = WIRELESS_BT_PROFILES,
    .get_profile   = bt_get_profile,
    .set_profile   = bt_set_profile,
    .unpair        = bt_unpair,
};

static host_driver_t p2g4_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid = wireless_send_raw_hid,
#endif
    .is_connected  = wireless_is_connected,
    .can_send_nkro = wireless_can_send_nkro,
    .connect       = p2g4_connect,
    .unpair        = p2g4_unpair,
};

__attribute__((weak)) void wireless_bt_profile_changed_kb(uint8_t profile) {}

void wireless_host_connected(connection_host_t host) {
    if (host == CONNECTION_HOST_USB) {
        usb_start();
    } else {
        // Also when booting straight into another host: QMK starts USB regardless.
        usb_stop();
    }
    if (host != CONNECTION_HOST_BLUETOOTH && host != CONNECTION_HOST_2P4GHZ) {
        wireless_switch(DEVS_USB, false);
    }
}

void wireless_init(uint8_t profile) {
    bt_profile = profile < WIRELESS_BT_PROFILES ? profile : 0;
    md_init();
    connection_register_host(CONNECTION_HOST_BLUETOOTH, &bt_driver);
    connection_register_host(CONNECTION_HOST_2P4GHZ, &p2g4_driver);
}

void wireless_start(void) {
    started = true;
    wireless_reconnect();
}

void wireless_task(void) {
    lpwr_task();
    md_main_task();
    usb_suspend_task();
}

#ifdef BATTERY_DRIVER_CUSTOM
// The module measures the battery; report its last reading to QMK's battery API.
void battery_driver_init(void) {}

uint8_t battery_driver_sample_percent(void) {
    return *md_getp_bat();
}
#endif
