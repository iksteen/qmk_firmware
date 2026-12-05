// Copyright 2025 QMK
// SPDX-License-Identifier: GPL-2.0-or-later
#include "connection.h"
#include "eeconfig.h"
#include "host.h"
#include "util.h"

#ifdef BLUETOOTH_ENABLE
#    include "bluetooth.h"
#endif

// ======== DEPRECATED DEFINES - DO NOT USE ========
#ifdef OUTPUT_DEFAULT
#    undef CONNECTION_HOST_DEFAULT
#    define CONNECTION_HOST_DEFAULT OUTPUT_DEFAULT
#endif

__attribute__((weak)) void set_output_user(uint8_t output) {}
// ========

#define CONNECTION_HOST_INVALID 0xFF

#ifndef CONNECTION_HOST_DEFAULT
#    define CONNECTION_HOST_DEFAULT CONNECTION_HOST_AUTO
#endif

typedef struct connection_host_entry_t {
    connection_host_t host;
    host_driver_t    *driver; // NULL: the USB stack's driver, see host_set_driver()
} connection_host_entry_t;

// Hosts in auto-detection priority order.
static const connection_host_entry_t hosts[] = {
    {CONNECTION_HOST_USB, NULL},
#ifdef BLUETOOTH_ENABLE
    {CONNECTION_HOST_BLUETOOTH, &bluetooth_driver},
#endif
};

#define HOST_COUNT ARRAY_SIZE(hosts)

static const connection_host_entry_t *find_host(connection_host_t host) {
    for (uint8_t i = 0; i < HOST_COUNT; i++) {
        if (hosts[i].host == host) {
            return &hosts[i];
        }
    }
    return NULL;
}

bool connection_host_is_available(connection_host_t host) {
    return host == CONNECTION_HOST_AUTO || host == CONNECTION_HOST_NONE || find_host(host) != NULL;
}

host_driver_t *connection_get_host_driver(connection_host_t host) {
    const connection_host_entry_t *entry = find_host(host);
    if (!entry) {
        return NULL;
    }
    return entry->driver ? entry->driver : host_get_driver();
}

// Hosts that next/prev cycle through: 'auto', then every available host.
#define CANDIDATE_COUNT (1 + HOST_COUNT)

static connection_host_t candidate(uint8_t index) {
    return index == 0 ? CONNECTION_HOST_AUTO : hosts[index - 1].host;
}

static connection_config_t config = {.desired_host = CONNECTION_HOST_INVALID};

void eeconfig_update_connection_default(void) {
    config.desired_host = CONNECTION_HOST_DEFAULT;

    eeconfig_update_connection(&config);
}

void connection_init(void) {
    eeconfig_read_connection(&config);
    if (config.desired_host == CONNECTION_HOST_INVALID) {
        eeconfig_update_connection_default();
    }
}

__attribute__((weak)) void connection_host_changed_user(connection_host_t host) {}
__attribute__((weak)) void connection_host_changed_kb(connection_host_t host) {}

static void handle_host_changed(void) {
    connection_host_changed_user(config.desired_host);
    connection_host_changed_kb(config.desired_host);

    // TODO: Remove deprecated callback
    set_output_user(config.desired_host);
}

void connection_set_host_noeeprom(connection_host_t host) {
    if (config.desired_host == host || !connection_host_is_available(host)) {
        return;
    }

    config.desired_host = host;

    handle_host_changed();
}

void connection_set_host(connection_host_t host) {
    connection_set_host_noeeprom(host);

    eeconfig_update_connection(&config);
}

void connection_next_host_noeeprom(void) {
    uint8_t next = 0;
    for (uint8_t i = 0; i < CANDIDATE_COUNT; i++) {
        if (candidate(i) == config.desired_host) {
            next = i == CANDIDATE_COUNT - 1 ? 0 : i + 1;
            break;
        }
    }

    connection_set_host_noeeprom(candidate(next));
}

void connection_next_host(void) {
    connection_next_host_noeeprom();

    eeconfig_update_connection(&config);
}

void connection_prev_host_noeeprom(void) {
    uint8_t next = 0;
    for (uint8_t i = 0; i < CANDIDATE_COUNT; i++) {
        if (candidate(i) == config.desired_host) {
            next = i == 0 ? CANDIDATE_COUNT - 1 : i - 1;
            break;
        }
    }

    connection_set_host_noeeprom(candidate(next));
}

void connection_prev_host(void) {
    connection_prev_host_noeeprom();

    eeconfig_update_connection(&config);
}

connection_host_t connection_get_host_raw(void) {
    return config.desired_host;
}

connection_host_t connection_auto_detect_host(void) {
    for (uint8_t i = 0; i < HOST_COUNT; i++) {
        host_driver_t *driver = connection_get_host_driver(hosts[i].host);
        if (driver && (!driver->is_connected || driver->is_connected())) {
            return hosts[i].host;
        }
    }

    return CONNECTION_HOST_NONE;
}

connection_host_t connection_get_host(void) {
    connection_host_t host = config.desired_host;

    // A stored host that this firmware doesn't provide falls back to auto-detection.
    if (host == CONNECTION_HOST_AUTO || !connection_host_is_available(host)) {
        return connection_auto_detect_host();
    }
    return host;
}
