// Copyright 2026 QMK
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string>

#include "keycode.h"
#include "test_common.hpp"

extern "C" {
#include "connection.h"
}

using testing::_;
using testing::NiceMock;

namespace {

// A second host standing in for a 2.4GHz dongle.
host_driver_t     dongle_driver           = {};
int               dongle_keyboard_reports = 0;
report_keyboard_t dongle_last_report      = {};
std::string       dongle_events;

void dongle_send_keyboard(report_keyboard_t *report) {
    dongle_keyboard_reports++;
    dongle_last_report = *report;
    dongle_events += report->keys[0] ? "P" : "R";
}

void dongle_connect(void) {
    dongle_events += "C";
}

void dongle_disconnect(void) {
    dongle_events += "D";
}

} // namespace

// Keyboard hooks, recorded for the dongle only.
extern "C" void host_connect_active_driver_kb(connection_host_t host) {
    if (host == CONNECTION_HOST_2P4GHZ) dongle_events += "c";
}

extern "C" void host_disconnect_active_driver_kb(connection_host_t host) {
    if (host == CONNECTION_HOST_2P4GHZ) dongle_events += "d";
}

class Connection : public TestFixture {
   public:
    static void SetUpTestCase() {
        TestFixture::SetUpTestCase();
        dongle_driver.send_keyboard = dongle_send_keyboard;
        dongle_driver.connect       = dongle_connect;
        dongle_driver.disconnect    = dongle_disconnect;
        connection_register_host(CONNECTION_HOST_2P4GHZ, &dongle_driver);
    }

    void SetUp() override {
        dongle_keyboard_reports = 0;
        dongle_events.clear();
    }

    void TearDown() override {
        NiceMock<TestDriver> driver;
        connection_set_host_noeeprom(CONNECTION_HOST_AUTO);
        run_one_scan_loop();
    }
};

TEST_F(Connection, RegisteredHostIsAvailable) {
    EXPECT_TRUE(connection_host_is_available(CONNECTION_HOST_USB));
    EXPECT_TRUE(connection_host_is_available(CONNECTION_HOST_2P4GHZ));
    EXPECT_FALSE(connection_host_is_available(CONNECTION_HOST_BLUETOOTH));
    EXPECT_FALSE(connection_host_is_available((connection_host_t)(CONNECTION_HOST_CUSTOM + 3)));
    EXPECT_EQ(connection_get_host_driver(CONNECTION_HOST_2P4GHZ), &dongle_driver);
    EXPECT_EQ(connection_get_host_driver(CONNECTION_HOST_NONE), nullptr);
}

TEST_F(Connection, RegisterRejectsInvalidHosts) {
    EXPECT_FALSE(connection_register_host(CONNECTION_HOST_AUTO, &dongle_driver));
    EXPECT_FALSE(connection_register_host(CONNECTION_HOST_NONE, &dongle_driver));
    EXPECT_FALSE(connection_register_host(CONNECTION_HOST_USB, &dongle_driver));
    EXPECT_FALSE(connection_register_host(CONNECTION_HOST_2P4GHZ, &dongle_driver));
    EXPECT_FALSE(connection_register_host((connection_host_t)(CONNECTION_HOST_CUSTOM + 1), nullptr));
}

TEST_F(Connection, AutoUsesUsb) {
    TestDriver driver;
    auto       key = KeymapKey(0, 0, 0, KC_A);
    set_keymap({key});

    EXPECT_EQ(connection_get_host(), CONNECTION_HOST_USB);

    EXPECT_REPORT(driver, (key.report_code));
    EXPECT_EMPTY_REPORT(driver);
    tap_key(key);
    VERIFY_AND_CLEAR(driver);
    EXPECT_EQ(dongle_keyboard_reports, 0);
}

TEST_F(Connection, ReportsGoToSelectedHost) {
    TestDriver driver;
    auto       key = KeymapKey(0, 0, 0, KC_A);
    set_keymap({key});

    connection_set_host_noeeprom(CONNECTION_HOST_2P4GHZ);
    EXPECT_EQ(connection_get_host(), CONNECTION_HOST_2P4GHZ);

    EXPECT_NO_REPORT(driver);
    run_one_scan_loop();
    tap_key(key);
    VERIFY_AND_CLEAR(driver);

    EXPECT_EQ(dongle_keyboard_reports, 2);
    EXPECT_EQ(dongle_last_report.keys[0], 0);
}

TEST_F(Connection, NoneSendsNothing) {
    TestDriver driver;
    auto       key = KeymapKey(0, 0, 0, KC_A);
    set_keymap({key});

    connection_set_host_noeeprom(CONNECTION_HOST_NONE);

    EXPECT_NO_REPORT(driver);
    run_one_scan_loop();
    tap_key(key);
    VERIFY_AND_CLEAR(driver);
    EXPECT_EQ(dongle_keyboard_reports, 0);
}

TEST_F(Connection, UnavailableHostIsIgnored) {
    connection_set_host_noeeprom(CONNECTION_HOST_2P4GHZ);
    connection_set_host_noeeprom(CONNECTION_HOST_BLUETOOTH);
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_2P4GHZ);

    connection_set_host_noeeprom((connection_host_t)(CONNECTION_HOST_CUSTOM + 3));
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_2P4GHZ);
}

TEST_F(Connection, NextAndPrevCycleThroughAvailableHosts) {
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_AUTO);

    connection_next_host_noeeprom();
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_USB);
    connection_next_host_noeeprom();
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_2P4GHZ);
    connection_next_host_noeeprom();
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_AUTO);

    connection_prev_host_noeeprom();
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_2P4GHZ);
    connection_prev_host_noeeprom();
    EXPECT_EQ(connection_get_host_raw(), CONNECTION_HOST_USB);
}

TEST_F(Connection, SwitchingHostReleasesKeysOnOldHost) {
    TestDriver driver;
    auto       key = KeymapKey(0, 0, 0, KC_A);
    set_keymap({key});

    EXPECT_REPORT(driver, (key.report_code));
    key.press();
    run_one_scan_loop();
    VERIFY_AND_CLEAR(driver);

    // The held key is released on USB before reports go to the dongle.
    EXPECT_EMPTY_REPORT(driver);
    connection_set_host_noeeprom(CONNECTION_HOST_2P4GHZ);
    run_one_scan_loop();
    VERIFY_AND_CLEAR(driver);

    EXPECT_NO_REPORT(driver);
    key.release();
    run_one_scan_loop();
    VERIFY_AND_CLEAR(driver);
    EXPECT_EQ(dongle_keyboard_reports, 0);
}

TEST_F(Connection, DriverIsConnectedAndDisconnected) {
    TestDriver driver;
    auto       key = KeymapKey(0, 0, 0, KC_A);
    set_keymap({key});

    connection_set_host_noeeprom(CONNECTION_HOST_2P4GHZ);
    run_one_scan_loop();
    EXPECT_EQ(dongle_events, "Cc");

    key.press();
    run_one_scan_loop();

    // Keys are released on the dongle before its driver and the hooks are told.
    EXPECT_NO_REPORT(driver);
    connection_set_host_noeeprom(CONNECTION_HOST_USB);
    run_one_scan_loop();
    EXPECT_EQ(dongle_events, "CcPRDd");
    VERIFY_AND_CLEAR(driver);

    EXPECT_NO_REPORT(driver);
    key.release();
    run_one_scan_loop();
    VERIFY_AND_CLEAR(driver);
}
