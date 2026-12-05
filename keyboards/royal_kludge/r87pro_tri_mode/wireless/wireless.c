// Copyright 2024 Su (@isuua)
// Copyright 2026 Ingmar Steen (@iksteen)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "wireless.h"

static uint8_t wls_devs = DEVS_USB;

void last_matrix_activity_trigger(void);

static bool wireless_ready_to_send(void) {
    if (*md_getp_state() == MD_STATE_PAIRING) {
        return false;
    }

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        // Ask the module to reconnect to the current device.
        wireless_devs_change(wls_devs, wls_devs, false);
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

host_driver_t wireless_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid = wireless_send_raw_hid,
#endif
};

void wireless_init(void) {
    md_init();
}

__attribute__((weak)) void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset) {}

__attribute__((weak)) void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    wireless_devs_change_user(old_devs, new_devs, reset);
}

/**
 * Switch to another device. `reset` clears the pairing on that slot and starts
 * pairing.
 */
void wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset) {
    bool changed = (old_devs == DEVS_USB) ? (new_devs != DEVS_USB) : (new_devs == DEVS_USB);

    if (changed) {
        set_transport((new_devs != DEVS_USB) ? TRANSPORT_WLS : TRANSPORT_USB);
    }

    if ((wls_devs != new_devs) || reset) {
        *md_getp_state()     = MD_STATE_DISCONNECTED;
        *md_getp_indicator() = 0;
    }

    wls_devs = new_devs;
    last_matrix_activity_trigger();

    md_devs_change(new_devs, reset);
    wireless_devs_change_kb(old_devs, new_devs, reset);
}

uint8_t wireless_get_current_devs(void) {
    return wls_devs;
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
